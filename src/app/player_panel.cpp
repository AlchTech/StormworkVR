#include "player_panel.hpp"
#include "game/input.hpp"
#include "headset/panel.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>

namespace {
constexpr double ON_SCREEN = 1.3;  // metres : le panneau occupe un peu plus de la moitie de l'ecran virtuel
constexpr double HALF = Headset::SCREEN_WIDTH / 2 / Headset::SCREEN_DISTANCE;
constexpr double GAME = double(VrMenu::BAR - 6) / VrMenu::WIDTH;  // hauteur laissee a l'ecran du jeu au-dessus de sa barre, sur la largeur de la tablette
constexpr double LARGE = 2.0, AWAY = 1.6;                         // metres : en grand, sa largeur, sa distance
constexpr unsigned long long LOWERED = 1500, IGNORED = 6000;      // ms : bras baisse ; tablette jamais regardee
cam::Vec3 along(const cam::Mat4& m, cam::Vec3 v) {
    return {m.at(0, 0) * v.x + m.at(0, 1) * v.y + m.at(0, 2) * v.z, m.at(1, 0) * v.x + m.at(1, 1) * v.y + m.at(1, 2) * v.z, m.at(2, 0) * v.x + m.at(2, 1) * v.y + m.at(2, 2) * v.z};
}
cam::Mat4 beside(double x, double y, double z) { return cam::pose(0, 0, 0, 1, {x, y, z}); }
}  // namespace

void PlayerPanel::load(const std::wstring& file) {
    file_ = file;
    FILE* in = nullptr;
    if (!_wfopen_s(&in, file.c_str(), L"rb") && in) {
        char text[4096];
        const size_t size = std::fread(text, 1, sizeof(text), in);
        std::fclose(in);
        settings.read(std::string(text, size));
    }
    saved_ = settings.text();
}

void PlayerPanel::save() {
    const std::string text = settings.text();
    if (file_.empty() || text == saved_) return;
    saved_ = text;
    FILE* out = nullptr;
    if (_wfopen_s(&out, file_.c_str(), L"wb") || !out) return;
    std::fwrite(text.data(), 1, text.size(), out);
    std::fclose(out);
}

void PlayerPanel::show(VrMenu::Page page) {
    if (page == VrMenu::KEYBOARD) keys_.show(page);
    else if (page < VrMenu::GAME) menu_.show(page);
}

VrMenu::Action PlayerPanel::update(const Input& in) {
    const hand::Pair& hands = in.frame.hands;
    origin_ = in.origin;
    aspect_ = in.aspect;
    if (in.tablet) there_at_ = in.now;
    if (in.tablet && in.reading) read_at_ = in.now, looked_ = true;

    // Tenir Y ou le bouton menu : ouvrir ou fermer. Appui court sur menu : fermer.
    const auto hold = [&](bool down, unsigned long long& since) {
        if (!down) { since = 0; return false; }
        if (!since) since = in.now;
        return in.now - since > game_input::LONG_PRESS + 50;
    };
    const bool was_menu = menu_since_ != 0, long_press = hold(hands[0].menu, menu_since_) | hold(hands[0].high, y_since_);
    if (long_press && !long_done_) {
        long_done_ = waiting_ = true;
        buzz(0.6f, 0);
        if (full()) close(); else show(in.bench ? VrMenu::CONTROLS : VrMenu::HOME);
    }
    if (!hands[0].menu && was_menu && !long_done_ && full()) close();
    if (!hands[0].menu && !hands[0].high) long_done_ = false;
    if (in.playing && !settings.helped) {  // premiere partie en VR : montrer les touches, devant soi
        settings.helped = 1;
        forced_ = true;
        show(hands[0].bare || hands[1].bare ? VrMenu::GESTURES : VrMenu::CONTROLS);
    }
    if (in.bench && settings.helped == 1) { settings.helped = 2; forced_ = true; show(VrMenu::CONTROLS); }
    menu_.at_bench = in.bench;
    // Clavier : tout seul devant un pave numerique ; il s'en va avec sa fenetre.
    if (in.keypad && !keypad_was_) keys_.show(VrMenu::KEYBOARD);
    else if (in.playing && !was_playing_) keys_.close();
    if (!in.at_helm && menu_.open() && menu_.page() == VrMenu::SEAT) menu_.close();
    bar_.at_seat = in.at_helm;
    keypad_was_ = in.keypad;
    was_playing_ = in.playing;
    if (!menu_.open()) forced_ = false;

    // Ou : la tablette perdue de vue un instant ne fait pas sauter le menu.
    // Agrandir ne vaut que pour l'ecran ouvert : garde d'une fois sur l'autre, il laissait la tablette sans ses boutons (partie du 29/12).
    if (!menu_.open() && !in.game && !keys_.open()) big_ = false;
    free_ = big_ || forced_ || in.on_screen || (!in.tablet && in.now - there_at_ > 1000);
    VrMenu::Action action = VrMenu::NOTHING;
    const bool opened = (menu_.open() && !menu_was_) || (in.game && !game_was_);
    if (opened) { opened_at_ = in.now; looked_ = in.tablet && in.reading; if (held() && !looked_) buzz(0.7f, 0); }
    menu_was_ = menu_.open();
    game_was_ = in.game;
    // Bras baisse : on range la tablette. Ce que le jeu a ouvert de lui-meme reste ouvert.
    const bool away = held() && in.now - (std::max)(read_at_, opened_at_) > (looked_ ? LOWERED : IGNORED);
    if (away && menu_.open()) menu_.close();
    else if (away && in.game && in.ours && !in.keypad) { action = VrMenu::SHUT; opened_at_ = in.now; }
    calling_ = held() && (menu_.open() || in.game) && !(in.tablet && in.reading) && in.now - (std::max)(read_at_, opened_at_) > 400;

    lay_out(in);

    // Ce que vise une main : du bout de l'index d'abord ; sinon au rayon, sauf la tablette au repos.
    struct Target { VrMenu* menu; const Surface* at; double x = 0, y = 0; } targets[] = {{&keys_, &keys_at_}, {&menu_, &menu_at_}, {&bar_, &bar_at_}};
    VrMenu* on = nullptr;
    VrMenu::Input pointed;
    bool touched = false;
    spot = {};
    near_ = false;
    distance_ = 1.5;
    const auto within = [](const VrMenu& menu, double y) { return y * VrMenu::HEIGHT >= menu.top() && y * VrMenu::HEIGHT < menu.bottom(); };
    if (in.on_screen) {
        const cam::Vec3 way = along(in.origin, {in.dot_x * HALF, in.dot_y * HALF / in.aspect, -1});
        for (Target& t : targets) if (!on && t.at->shown && in.dot && panel::hit(t.at->place, t.at->size, hand::position(in.origin), way, pointed.x, pointed.y, distance_) && within(*t.menu, pointed.y)) on = t.menu;
    } else {
        double depth = 0;
        const void* on_now = nullptr;
        for (int i = 1; i >= (held() ? 1 : 0) && !on_now && !moving_; --i) {
            if (!hands[i].visible || !hands[i].has_joints) continue;
            const cam::Vec3 tip = hand::position(hands[i].joints[hand::INDEX_TIP]);
            if (held() && in.tablet) {
                const cam::Vec3 p = hand::position(cam::rigid_inverse(in.place) * hands[i].joints[hand::INDEX_TIP]);
                near_ = std::abs(p.x) < wide_ / 2 + 0.05 && std::abs(p.y) < wide_ / 2 + 0.05 && p.z > -0.03 && p.z < 0.16;
            }
            for (Target& t : targets) if (!on_now && t.at->shown && panel::touch(t.at->place, t.at->size, tip, pointed.x, pointed.y, depth) && within(*t.menu, pointed.y)) { on = t.menu; on_now = t.menu; hand_ = i; }
            if (!on_now && screen.on && screen.shown) {
                double x = 0, y = 0;
                const double sheet = screen.height / screen.width * VrMenu::WIDTH / VrMenu::HEIGHT;  // panel::touch compte en feuilles de menu
                if (panel::touch(screen.place, screen.width, tip, x, y, depth) && std::abs(y - 0.5) < sheet / 2) { spot = {true, true, false, 2 * x - 1, -2 * (y - 0.5) / sheet, 0}; on_now = &screen; hand_ = i; }
            }
        }
        if (on_now) {
            touched = true;
            distance_ = 0;
            const bool pressed = depth > (finger_on_ == on_now && finger_ > 0.004 ? 0.0 : 0.004);  // s'enfonce de 4 mm, ressort a la surface
            finger_ = depth;
            finger_on_ = on_now;
            pointed.click = spot.pressed = pressed;
            if (on) spot = {};
        } else {
            finger_ = -1;
            finger_on_ = nullptr;
            if (held()) hand_ = 1;
            else if (full()) { for (int i = 0; i < 2; ++i) if (hands[i].visible && (hands[i].trigger > 0.5f || !hands[1 - i].visible)) hand_ = i; }
            else for (int i = 1; i >= 0; --i) { double x = 0, y = 0, far_ = 0; for (const Target& t : targets) if (hands[i].visible && t.at->shown && panel::hit(t.at->place, t.at->size, hand::position(hands[i].aim), along(hands[i].aim, {0, 0, -1}), x, y, far_) && within(*t.menu, y)) hand_ = i; }
            const hand::Hand& hand = hands[hand_];
            const cam::Vec3 from = hand::position(hand.aim), way = along(hand.aim, {0, 0, -1});
            if (hand.visible) for (Target& t : targets) if (double far_ = 0; !on && t.at->shown && t.menu->page() != VrMenu::DOCK && panel::hit(t.at->place, t.at->size, from, way, pointed.x, pointed.y, far_) && within(*t.menu, pointed.y)) on = t.menu, distance_ = far_;
            if (!on && hands[1].visible && screen.on && screen.shown) {
                double x = 0, y = 0, far_ = 0;
                const double sheet = screen.height / screen.width * VrMenu::WIDTH / VrMenu::HEIGHT;
                if (panel::hit(screen.place, screen.width, hand::position(hands[1].aim), along(hands[1].aim, {0, 0, -1}), x, y, far_) && std::abs(y - 0.5) < sheet / 2) spot = {true, false, false, 2 * x - 1, -2 * (y - 0.5) / sheet, far_};
            }
            if (free_) move_panel(hand, in.frame.eyes[0].pose, on == &menu_ && pointed.y * VrMenu::HEIGHT < VrMenu::HEADER);
        }
    }
    on_panel_ = on != nullptr;
    waiting_ |= busy();
    const hand::Hand& hand = hands[hand_];
    if (!touched) pointed.click = !moving_ && (hand.trigger > 0.5f || (hand.bare && hand.squeeze > 0.5f));
    pointed.on_panel = on && !moving_;
    pointed.now = in.now;
    const VrMenu::Input nothing{false, 0, 0, false, false, in.now};
    for (Target& t : targets) {
        if (!t.menu->open()) continue;
        const int before = t.menu->hovered(), clicks = t.menu->clicks();
        VrMenu::Input given = t.menu == on ? pointed : nothing;
        given.back = t.menu == &menu_ && hands[1].high && full();
        const VrMenu::Action asked = t.menu->update(given, settings);
        if (t.menu->clicks() != clicks) buzz(0.5f, hand_);
        else if (t.menu->hovered() != before && t.menu->hovered() >= 0) buzz(0.12f, hand_);
        switch (asked) {
        case VrMenu::NOTHING: break;
        case VrMenu::MENU: show(VrMenu::HOME); break;
        case VrMenu::SEAT_KEYS: show(VrMenu::SEAT); break;
        case VrMenu::KEYS: if (keys_.open()) keys_.close(); else keys_.show(VrMenu::KEYBOARD); break;
        case VrMenu::BIG: big_ = !big_; forced_ = false; opened_at_ = in.now; looked_ = true; break;
        default: action = asked;
        }
    }
    if (!pointed.click) save();
    if (!busy() && !menu_.open()) {
        moving_ = false;
        if (waiting_) {
            waiting_ = false;
            for (const hand::Hand& h : hands.hands) if (h.trigger > 0.3f || h.menu || h.low || h.high) waiting_ = true;
        }
    }
    return action;
}

void PlayerPanel::lay_out(const Input& in) {
    const double dt = (std::min)(0.1, double(in.now - last_) / 1000);
    last_ = in.now;
    const bool unfolds = held() && (menu_.open() || in.game || keys_.open());
    wide_ += ((unfolds ? OPENED : CLOSED) - wide_) * (1 - std::exp(-dt / 0.07));
    // La barre : sous un ecran du jeu, ou sur la tablette au repos quand on la regarde.
    const VrMenu::Page bar = in.game ? VrMenu::GAME : VrMenu::DOCK;
    const bool barred = !in.on_screen && (in.game ? !(full() && held()) : in.tablet && in.reading && !free_ && !menu_.open() && !keys_.open());
    if (!barred) bar_.close();
    else if (!bar_.open() || bar_.page() != bar) bar_.show(bar);
    menu_at_.shown = menu_.open();
    keys_at_.shown = keys_.open();
    bar_at_.shown = barred;
    screen.on = in.game && !in.on_screen;
    screen.held = held();
    screen.shown = screen.on && !(full() && held());
    const bool fresh = !was_free_ || was_on_screen_ != in.on_screen;
    if (free_) in_front_of(in, fresh);
    else if (in.tablet) on_tablet(in.place);
    was_free_ = free_;
    was_on_screen_ = in.on_screen;
}

// A plat sur l'ecran de la tablette, fixe a elle ; le clavier sort dessous, comme un tiroir.
void PlayerPanel::on_tablet(const cam::Mat4& place) {
    menu_at_.size = bar_at_.size = keys_at_.size = wide_;
    menu_at_.place = bar_at_.place = place * beside(0, 0, 0.002);
    keys_at_.place = place * beside(0, -wide_ * SHAPE - 0.006, 0.002);
    screen.width = (std::min)(wide_, wide_ * GAME * aspect_);
    screen.height = screen.width / aspect_;
    screen.place = place * beside(0, wide_ * (SHAPE / 2 - GAME / 2), 0.001);
}
void PlayerPanel::carry(const cam::Mat4& place) { if (!free_) on_tablet(place); }

// En grand : devant le visage quand il s'ouvre, puis immobile. Sur l'ecran virtuel de l'accueil : a plat.
void PlayerPanel::in_front_of(const Input& in, bool fresh) {
    const cam::Mat4& head = in.frame.eyes[0].pose;
    const double yaw = std::atan2(head.at(0, 2), head.at(2, 2));
    const cam::Mat4 facing = cam::pose(0, std::sin(yaw / 2), 0, std::cos(yaw / 2), hand::position(head));
    const auto leaning = [](double half) { return cam::pose(std::sin(half), 0, 0, std::cos(half), {}); };
    if (in.on_screen) {
        const auto flat = [&](const VrMenu& menu, double size) {
            const double high = size * SHAPE, floor = -HALF * ON_SCREEN / in.aspect + 0.02;
            return in.origin * beside(0, menu.light() ? floor - high / 2 + high * menu.bottom() / VrMenu::HEIGHT : 0, -ON_SCREEN);
        };
        menu_at_ = {flat(menu_, panel::WIDTH), panel::WIDTH, menu_at_.shown};
        keys_at_ = {flat(keys_, 1.0), 1.0, keys_at_.shown};
    } else {
        const bool seat = menu_.page() == VrMenu::SEAT;
        if (menu_.open() && (fresh || !menu_put_ || (menu_at_.size < 0.5) != seat)) {
            menu_at_.size = seat ? 0.34 : panel::WIDTH;
            menu_at_.place = seat ? facing * beside(-0.42, -0.34, -0.50) * cam::pose(0, std::sin(0.25), 0, std::cos(0.25), {}) * leaning(-0.25) : facing * beside(0, -0.02, -1);
        }
        if (keys_.open() && (fresh || !keys_put_)) keys_at_ = {facing * beside(0, -0.50, -0.40) * leaning(-0.42), 0.62, true};
        if (in.game && (fresh || !game_put_)) {
            screen.width = LARGE;
            screen.height = LARGE / aspect_;
            screen.place = facing * beside(0, 0.05, -AWAY);
            // Sa barre dessous, un peu inclinee : seul le bas de sa feuille se voit, le haut de ce bas est accroche au bord de l'ecran.
            bar_at_.size = 0.9;
            const double shown_from = (VrMenu::BAR - VrMenu::HEIGHT / 2.0) / VrMenu::WIDTH * bar_at_.size;
            bar_at_.place = facing * beside(0, 0.05 - screen.height / 2 - 0.02, -AWAY + 0.02) * leaning(-0.15) * beside(0, shown_from, 0);
        }
    }
    menu_put_ = menu_.open();
    keys_put_ = keys_.open();
    game_put_ = in.game;
}

// En grand, prendre le bandeau du haut a la poignee : le menu suit la main, toujours tourne vers le visage.
void PlayerPanel::move_panel(const hand::Hand& hand, const cam::Mat4& head, bool on_header) {
    const cam::Vec3 from = hand::position(hand.aim), way = along(hand.aim, {0, 0, -1});
    const bool squeezing = hand.visible && hand.squeeze > 0.6f;
    if (!moving_ && squeezing && !was_squeezing_ && on_header) {
        moving_ = true;
        held_at_ = distance_;
        const cam::Vec3 center = hand::position(menu_at_.place);
        grabbed_ = {center.x - from.x - way.x * held_at_, center.y - from.y - way.y * held_at_, center.z - from.z - way.z * held_at_};
        buzz(0.4f, hand_);
    }
    was_squeezing_ = squeezing;
    if (!squeezing) moving_ = false;
    if (!moving_) return;
    const cam::Vec3 at{from.x + way.x * held_at_ + grabbed_.x, from.y + way.y * held_at_ + grabbed_.y, from.z + way.z * held_at_ + grabbed_.z};
    const double yaw = std::atan2(head.at(0, 3) - at.x, head.at(2, 3) - at.z);
    menu_at_.place = cam::pose(0, std::sin(yaw / 2), 0, std::cos(yaw / 2), at);
}

void PlayerPanel::silence(hand::Pair& commands) const {
    if (!busy() && !waiting_) return;
    for (hand::Hand& h : commands.hands) {  // squeeze reste : ouvrir un menu ne fait rien tomber
        h.trigger = h.stick_x = h.stick_y = 0;
        if (on_panel_ && !full()) continue;  // devant une petite barre, les boutons restent au jeu : fermer sa carte, son menu
        h.stick_click = h.low = h.high = h.menu = false;
    }
}

void PlayerPanel::draw(const cam::Fov& fov, const cam::Mat4& eye) const {
    if (bar_at_.shown && bar_.open()) panel::draw(bar_, settings, fov, eye, bar_at_.place, bar_at_.size, free_);
    if (menu_at_.shown && menu_.open()) panel::draw(menu_, settings, fov, eye, menu_at_.place, menu_at_.size, free_);
    if (keys_at_.shown && keys_.open()) panel::draw(keys_, settings, fov, eye, keys_at_.place, keys_at_.size, free_);
}

void PlayerPanel::draw_on_screen() const {
    draw({-HALF, HALF, -HALF / aspect_, HALF / aspect_}, origin_);
}

void PlayerPanel::hints(const Headset::Frame& frame, const HintState (&states)[2], unsigned long long now) {
    const cam::Mat4& eye = frame.eyes[0].pose;
    const auto ahead = [&](double side, double down, double far_) { return cam::Vec3{eye.at(0, 3) - far_ * eye.at(0, 2) + side * eye.at(0, 0) - down * eye.at(0, 1), eye.at(1, 3) - far_ * eye.at(1, 2) + side * eye.at(1, 0) - down * eye.at(1, 1), eye.at(2, 3) - far_ * eye.at(2, 2) + side * eye.at(2, 0) - down * eye.at(2, 1)}; };
    for (int i = 0; i < 2; ++i) {
        const hand::Hand& hand = frame.hands[i];
        Hint& h = hints_[i];
        HintState state = states[i];
        const int holding = (state.item || state.object || state.ladder || state.helm || state.key ? 1 : 0) + (state.post ? 2 : 0);
        if (holding != h.holding) { h.holding = holding; h.since = now; }
        if (state.item && hand.trigger > 0.3f) h.since = 0;  // il s'en sert : il a compris
        state.bare = hand.bare;
        state.menu = i == 0 && !state.item && !state.object && now < reminder_until;
        state.since = now - h.since;
        const char* const text = settings.hints && hand.visible && !busy() && !(i == 1 && near_) ? hint(state) : nullptr;
        h.text = text ? text : "";
        h.at = hand::position(hand.has_joints ? hand.joints[hand::PALM] : hand.grip);
        h.at.y += state.below ? -0.16 : 0.11;
        if (state.gear && state.behind) h.at = ahead(i ? 0.10 : -0.10, 0.09, 0.4);  // la main est derriere l'epaule : le conseil s'affiche devant, de son cote
    }
    if (calling_) { hints_[0].text = "Regardez la tablette, \xC3\xA0 votre avant-bras gauche"; hints_[0].at = ahead(0, 0.10, 0.6); }
}

void PlayerPanel::draw_hints(const cam::Fov& fov, const cam::Mat4& eye) const {
    for (const Hint& h : hints_) if (!h.text.empty()) panel::label(h.text.c_str(), fov, eye, h.at);
}
