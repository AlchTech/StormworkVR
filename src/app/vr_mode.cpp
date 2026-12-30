#include "body_moves.hpp"
#include "recorder.hpp"
#include "vr_mode.hpp"
#include "pilot.hpp"
#include "number_entry.hpp"
#include "map_view.hpp"
#include "player_panel.hpp"
#include "core/words.hpp"
#include "core/carry_force.hpp"
#include "core/centering.hpp"
#include "core/reach.hpp"
#include "core/spyglass.hpp"
#include "core/stopwatch.hpp"
#include "core/touch_feel.hpp"
#include "core/aiming.hpp"
#include "core/footing.hpp"
#include "core/gestures.hpp"
#include "core/crouch.hpp"
#include "core/harness.hpp"
#include "core/firearm.hpp"
#include "core/item_hands.hpp"
#include "core/item_hold.hpp"
#include "core/item_names.hpp"
#include "core/last_seen.hpp"
#include "core/limb.hpp"
#include "core/pack.hpp"
#include "core/workshop.hpp"
#include "game/body.hpp"
#include "game/held_objects.hpp"
#include "game/camera.hpp"
#include "game/input.hpp"
#include "game/game_keys.hpp"
#include "headset/hand_model.hpp"
#include "headset/headset.hpp"
#include "headset/panel.hpp"
#include "render/stereo.hpp"

#include <GL/gl.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <memory>
#include <stdexcept>
#include <vector>

namespace {
// ======================== Etat ========================
std::unique_ptr<Headset>& headset = *new std::unique_ptr<Headset>;  // jamais detruit : la fermeture du jeu n'attend pas SteamVR
std::unique_ptr<Pilot> pilot;       // essais simules seulement
bool prepared = false, broken = false;  // broken : impossible sur cette machine
bool stereo_ready = false;
bool wanted = true;                 // VR demandee par le joueur (Ctrl+Tab)
bool lost = false;                  // VR coupee par une erreur, pas par le joueur : reessayer
int retries = 0;
bool frame_open = false;
Headset::Frame frame;
bool origin_known = false;
cam::Mat4 origin;                   // position et cap de la tete au repos
bool menu_mode = true;              // souris libre : menu, carte, editeur
unsigned long long keypad_until = 0;  // un pave numerique vient d'etre actionne
bool number_entry = false;            // et sa fenetre est ouverte
bool keypad_large = false;            // le grand modele : deux nombres
NumberEntry numbers;                  // choisit ses champs a la place du joueur
Stopwatch frame_clock;                      // ou passe le temps de chaque image
bool screen_mode = true;            // image precedente : ecran virtuel plutot que scene en relief
bool framed = false;                // accueil, etabli : un monde du jeu qui n'est pas vu par les yeux du personnage, montre a travers une vitre
bool benching = false;              // c'est l'etabli, ou l'on construit
Workshop workshop;                  // les manettes devant l'etabli
bool game_screen = false;           // carte, pause, fenetre d'un pave : un ecran du jeu ouvert en pleine partie
MapView map_view;
double window_aspect = 1;
Aiming aiming;
ItemHands item_hands;
Pack pack;                          // ce que le joueur porte : hanches, sac a dos
Spyglass spyglass;                  // les jumelles, devant les yeux
int tools_out[2] = {0, 0};          // ce que tient chaque main, par numero
Firearm firearm;                    // l'arme en main
float tablet_gas = 0;               // gaz demandes sur la tablette : 1, -1
struct { int id = 0; cam::Mat4 place; } aims[2];  // les armes montrees dans cette image, repere de la tete au repos : leur visee se dessine par-dessus
int reloading = -1;                 // et la main qui la tient pendant qu'on la recharge
int remote = -1;                    // la main qui telecommande un engin, -1 : aucune
solid::Body bodies[2];              // mains arretees par le decor
std::vector<float> solids;          // triangles autour des mains, espace du casque : ils les cachent
cam::Vec3 shown_offset[2];          // ecart entre la vraie main et celle affichee, repere de la tete au repos
Aiming::Output aimed;
struct Pointer { bool shown = false; double x = 0, y = 0, distance = 0; } pointer;  // ce que vise la main sur l'interface
PlayerPanel panel;                  // reglages et aide du joueur
std::wstring folder;                // celui du module : reglages, photos
ULONGLONG worn_at = 0;               // derniere image montree dans le casque
ULONGLONG settled_at = 0;           // casque remis : recentrer de nouveau a cet instant, une fois bien en place

// Espace du casque -> tete au repos, a l'echelle du jeu : taille et hauteur choisies par le joueur.
double player_size() { return panel.settings.world / 100.0; }
cam::Mat4 at_rest(const cam::Mat4& real) {
    cam::Mat4 m = cam::rigid_inverse(origin) * real;
    for (int l = 0; l < 3; ++l) m.at(l, 3) *= player_size();
    m.at(1, 3) += panel.settings.height / 100.0;
    return m;
}

// Deplacer l'origine dans son propre repere (metres du jeu, radians).
void shift_origin(cam::Vec3 by, double yaw = 0) { origin = origin * cam::pose(0, std::sin(yaw / 2), 0, std::cos(yaw / 2), cam::scale(by, 1 / player_size())); }

// La tete, la ou elle est, devient les yeux du personnage.
void recenter(Log log) {
    const cam::Mat4& left = frame.eyes[0].pose;
    const double yaw = std::atan2(left.at(0, 2), left.at(2, 2));
    const cam::Vec3 a = hand::position(left), b = hand::position(frame.eyes[1].pose);
    if (origin_known) {
        char line[120];
        std::snprintf(line, sizeof(line), "vue recentree : tete deplacee de %+.0f cm en hauteur", ((a.y + b.y) / 2 - origin.at(1, 3)) * 100);
        log(line);
    }
    origin = cam::pose(0, std::sin(yaw / 2), 0, std::cos(yaw / 2), {(a.x + b.x) / 2, (a.y + b.y) / 2, (a.z + b.z) / 2});
    origin_known = true;
    pack.face(0);
    if (frame.floor_known) { char line[80]; std::snprintf(line, sizeof(line), "yeux a %.2f m du sol : joueur %s", origin.at(1, 3) - frame.floor, origin.at(1, 3) - frame.floor < reach::SITTING ? "assis" : "debout"); log(line); }
}

// Rendre la main au jeu : plus aucune commande ni camera venant de nous.
void pause() {
    frame_open = false;
    if (stereo_ready) stereo::end([](const char*) {});
    game_camera::set_anchor(false, 0);
    game_camera::disable();
    game_input::release();
    aiming.stop();
    stereo::wear({}, {}, {});
    for (int i = 0; i < 2; ++i) stereo::hold_object(i, {});
    for (solid::Body& body : bodies) body.forget();
    solids.clear();
    stereo::move_parts({});  // poignees et boutons reviennent en place
    aimed = {};
    pointer = {};
    frame.hands = {};
    screen_mode = true;
}

void turn_off(HDC dc) {
    game_input::keep_awake(WindowFromDC(dc), false);
    pause();
    origin_known = false;
    headset->disconnect(dc);
    game_input::unfit(WindowFromDC(dc));
}

// ======================== Activation ========================
void prepare(HDC dc, Log log) {
    if (!headset) headset = make_openxr_headset();
    HMODULE self = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, reinterpret_cast<LPCWSTR>(&prepare), &self);
    wchar_t own[MAX_PATH]{};
    GetModuleFileNameW(self, own, MAX_PATH);
    folder.assign(own, wcsrchr(own, L'\\') + 1);
    if (pilot) { panel.settings.helped = 2; panel.settings.arms = 100; }  // essais : positions exactes, quels que soient les reglages du joueur
    else panel.load(folder + L"swvr_reglages.txt");
    RECT area{};
    GetClientRect(WindowFromDC(dc), &area);
    const int width = area.right > 0 ? area.right : 1280, height = area.bottom > 0 ? area.bottom : 720;
    broken = true;
    headset->prepare(dc, width, height);
    broken = false;
    stereo_ready = stereo::install(game_camera::source(), log);
    game_input::install(log);
    if (stereo_ready) game_camera::install(log);
    if (stereo_ready) {
        wchar_t game[MAX_PATH]{};
        GetModuleFileNameW(nullptr, game, MAX_PATH);
        const std::wstring home(game, wcsrchr(game, L'\\') + 1);
        log(("poignees et boutons : " + std::to_string(stereo::load_parts(home + L"rom\\meshes")) + " modeles reconnus").c_str());
        stereo::load_places(home + L"rom\\data\\tiles", log);
    }
    char line[128];
    std::snprintf(line, sizeof(line), "module pret : %dx%d par oeil%s%s", width, height, stereo_ready ? "" : ", relief indisponible", pilot ? " (simulation)" : "");
    log(line);
}

// Ctrl+Tab : activer ou desactiver la VR, comme dans Flight Simulator. Dans le casque : les deux
// sticks enfonces une seconde pour en sortir.
void follow_switch(HDC dc, Log log) {
    static bool was_down = false;
    static ULONGLONG sticks_since = 0;
    const bool keys = (GetAsyncKeyState(VK_CONTROL) & 0x8000) && (GetAsyncKeyState(VK_TAB) & 0x8000);
    // Le jeu au premier plan, ou le casque sur la tete : SteamVR ou Steam Link passent souvent devant sa fenetre.
    DWORD owner = 0;
    GetWindowThreadProcessId(GetForegroundWindow(), &owner);
    const bool ours = owner == GetCurrentProcessId() || (headset->connected() && GetTickCount64() - worn_at < 1000), down = keys && ours;
    if (static bool told = false; keys != told) { told = keys; if (keys && !ours) log("Ctrl+Tab ignore : une autre fenetre est devant le jeu"); }
    bool change = down && !was_down;
    was_down = down;
    if (frame.hands[0].stick_click && frame.hands[1].stick_click) {
        if (!sticks_since) sticks_since = GetTickCount64();
        if (GetTickCount64() - sticks_since > 1000 && wanted) change = true;
    } else {
        sticks_since = 0;
    }
    // SteamVR lance ou revenu apres le jeu : se connecter sans rien demander. Cinq essais, car un echec fige l'image un instant.
    if (lost && !wanted && !change) {
        static ULONGLONG look_at = 0, try_at = 0;
        static bool was_there = false;
        const ULONGLONG now = GetTickCount64();
        if (now > look_at) {
            look_at = now + 3000;
            const bool there = headset->available();
            if (there && !was_there) { retries = 0; try_at = now + 5000; }
            was_there = there;
            if (there && retries < 5 && now > try_at) { ++retries; try_at = now + 10000; wanted = true; log("SteamVR est la : connexion automatique"); }
        }
    }
    if (change) {
        lost = false;
        wanted = !wanted;
        log(wanted ? "VR activee par le joueur" : "VR desactivee par le joueur");
        MessageBeep(wanted ? MB_OK : MB_ICONASTERISK);
    }
    static int sharp = -1;  // la finesse de cette connexion ; changee sur la tablette, il faut la refaire
    if (wanted && headset->connected() && sharp != panel.settings.sharp && !panel.open()) { log("finesse de l'image changee : reconnexion"); turn_off(dc); }
    if (wanted && !headset->connected()) { sharp = panel.settings.sharp; headset->connect(dc, sharp, log); }
    if (!wanted && headset->connected()) turn_off(dc);
}

// Quand le jeu ne suit pas la frequence du casque, SteamVR n'affiche qu'une image sur deux :
// 72 images regulieres valent mieux que 45.
void watch_pace(Log log) {
    static ULONGLONG since = 0, settled = 0;
    static unsigned frames = 0;
    static int slow = 0;
    const ULONGLONG now = GetTickCount64();
    if (menu_mode) { since = 0; return; }
    if (!since) { since = now; frames = 0; }
    ++frames;
    if (now - since < 2000) return;
    const double measured = frames * 1000.0 / double(now - since), wished = headset->refresh_rate();
    since = now;
    frames = 0;
    slow = wished > 0 && measured < wished * 0.80 ? slow + 1 : 0;
    if (slow < 3 || now < settled) return;
    slow = 0;
    settled = now + 10000;
    headset->slow_down(measured, log);
}

std::string one_line(std::string text) {
    for (char& c : text) if (c == '\n') c = ',';
    return text;
}

// Forme reelle des manettes : ecart entre la direction visee et la prise en main, pour regler les objets tenus.
void describe_controllers(Log log) {
    for (int i = 0; i < 2; ++i) {
        const hand::Hand& hand = frame.hands[i];
        if (!hand.visible || hand.bare) continue;
        const cam::Mat4 d = cam::rigid_inverse(hand.grip) * hand.aim, wrist = cam::rigid_inverse(hand.grip) * hand.joints[hand::WRIST];
        char line[200];
        std::snprintf(line, sizeof(line), "manette %s : visee a (%.1f %.1f %.1f) cm de la prise, vers (%.2f %.2f %.2f) ; poignet a (%.1f %.1f %.1f) cm", i ? "droite" : "gauche",
                      d.at(0, 3) * 100, d.at(1, 3) * 100, d.at(2, 3) * 100, -d.at(0, 2), -d.at(1, 2), -d.at(2, 2), wrist.at(0, 3) * 100, wrist.at(1, 3) * 100, wrist.at(2, 3) * 100);
        log(line);
    }
}

// ======================== Mains ========================
// Le personnage est-il la, et voit-on par ses yeux ? Ni l'accueil, ni l'atelier, dont la vue entiere sert d'ecran.
bool in_person() {
    game_body::Now now;
    if (!game_body::now(now) || now.posture == Posture::UNKNOWN) return false;
    if (framed) return false;      // la vitre se referme avec le menu
    if (screen_mode) return true;  // la carte : le jeu ne dessine plus le monde
    const CameraSource::Standing& standing = stereo::shown_standing();
    const auto apart = [](double a, double b) { return std::remainder(a - b, 1000.0); };
    return cam::length({apart(standing.at.x, now.at.x), apart(standing.at.y, now.at.y), apart(standing.at.z, now.at.z)}) < 3;
}

void find_pointer() {
    pointer = {};
    if (game_screen) return;  // voir PlayerPanel::spot
    const hand::Hand& hand = frame.hands[panel.busy() ? panel.hand() : 1];
    const bool flat = screen_mode || framed;
    if (!hand.visible || (panel.busy() ? !flat : !menu_mode && !(screen_mode && panel.open()))) return;
    const cam::Mat4 aim = flat ? cam::rigid_inverse(origin) * hand.aim : at_rest(hand.aim);
    const cam::Vec3 from = hand::position(aim), way{-aim.at(0, 2), -aim.at(1, 2), -aim.at(2, 2)};
    if (!flat) {
        pointer.shown = stereo::panel_hit(from, way, pointer.x, pointer.y, pointer.distance);
        pointer.distance /= player_size();
    } else if (way.z < -0.05) {
        constexpr double half = Headset::SCREEN_WIDTH / 2;
        pointer.distance = (-Headset::SCREEN_DISTANCE - from.z) / way.z;
        pointer.x = (from.x + way.x * pointer.distance) / half;
        pointer.y = (from.y + way.y * pointer.distance) / (half / window_aspect);
        pointer.shown = pointer.distance > 0 && std::abs(pointer.x) <= 1 && std::abs(pointer.y) <= 1;
    }
}

void move(hand::Hand& hand, cam::Vec3 by) {
    const auto shift = [&](cam::Mat4& m) { m.at(0, 3) += by.x; m.at(1, 3) += by.y; m.at(2, 3) += by.z; };
    shift(hand.grip);
    shift(hand.aim);
    for (cam::Mat4& joint : hand.joints) shift(joint);
}

// Main ouverte posee sur une table, un mur : les doigts en suivent la forme. Une main sur deux a chaque image.
void lay_fingers(int i, const hand::Hand& felt, hand::Hand& hand) {
    static enfold::Bends goal[2], now[2];
    static float share[2] = {0, 0};
    static unsigned turn = 0;
    const bool open = hand.visible && !hand.bare && !aimed.wrapped[i] && hand.squeeze < 0.3f && hand.trigger < 0.3f;
    if ((turn++ / 2 & 1) == unsigned(i)) {
        bool rests = false;
        if (open && bodies[i].blocked()) {
            std::vector<solid::Triangle> faces;
            const cam::Vec3 palm = hand::position(felt.grip);
            for (const solid::Thing& thing : stereo::surroundings()) if (!thing.soft && faces.size() < 160) { const auto more = enfold::around(thing, palm, 0.17); faces.insert(faces.end(), more.begin(), more.end()); }
            goal[i].all(0);
            rests = !faces.empty() && faces.size() < 700 && enfold::rest_on(faces, felt.grip, i == 0, goal[i]);
        }
        share[i] = (std::max)(0.0f, (std::min)(1.0f, share[i] + (rests ? 0.25f : -0.35f)));
    }
    if (!open || share[i] <= 0) { now[i].all(0); return; }
    for (int f = 0; f < 5; ++f) for (int j = 0; j < 3; ++j) now[i].curls.at[f][j] += (goal[i].curls.at[f][j] * share[i] - now[i].curls.at[f][j]) * 0.25f;
    gestures::imagine_joints(hand, i == 0, nullptr, &now[i].curls);
    gestures::resize(hand, panel.settings.hands / 100.0);
}

// Doigts autour de l'equipement tenu, d'apres son vrai modele. Calcule une fois par equipement et par reglage de sa place.
void hold_item(int i, const parts::Model* item, const cam::Mat4& in_hand, hand::Hand& hand) {
    static const parts::Model* known[2] = {};
    static cam::Mat4 at[2];
    static enfold::Bends bends[2];
    if (!item || !hand.visible || hand.bare) { known[i] = nullptr; return; }
    double moved = 0;
    for (int k = 0; k < 16; ++k) moved = (std::max)(moved, std::abs(at[i].m[k] - in_hand.m[k]));
    if (known[i] != item || moved > 0.004) {
        const auto& corners = item->corners;
        std::vector<solid::Triangle> faces;
        const auto put = [&](const cam::Vec3& p) { return hand::position(in_hand * cam::pose(0, 0, 0, 1, p)); };
        for (size_t k = 0; k + 2 < corners.size() && faces.size() < 3000; k += 3) {
            const solid::Triangle t{put(corners[k]), put(corners[k + 1]), put(corners[k + 2])};
            if (cam::length(solid::closest_on(t, {})) < 0.17) faces.push_back(t);
        }
        known[i] = item;
        at[i] = in_hand;
        bends[i] = enfold::close_on(faces, {}, i == 0, false);
    }
    gestures::Curls curls = bends[i].curls;
    for (int j = 0; j < 3; ++j) curls.at[1][j] = (std::min)(1.0f, curls.at[1][j] + 0.12f * hand.trigger);  // l'index suit la gachette
    gestures::imagine_joints(hand, i == 0, nullptr, &curls);
    gestures::resize(hand, panel.settings.hands / 100.0);
}

// Montrer les mains la ou le decor les arrete.
void show_hands_stopped(const hand::Pair& felt) {
    static double closed[2] = {0, 0};  // 0 : main libre, 1 : refermee sur sa prise
    for (int i = 0; i < 2; ++i) {
        // Main refermee sur un barreau ou un objet : la paume y vient en un dixieme de seconde, les doigts l'enveloppent.
        hand::Hand& hand = frame.hands[i];
        closed[i] = (std::max)(0.0, (std::min)(1.0, closed[i] + (aimed.wrapped[i] ? 0.12 : -1.0)));
        if (aimed.wrapped[i] && hand.shown() && !hand.bare) {
            cam::Mat4 grip = aimed.shown_grip[i];  // tete au repos -> espace du casque
            grip.at(1, 3) -= panel.settings.height / 100.0;
            for (int l = 0; l < 3; ++l) grip.at(l, 3) /= player_size();
            hand.grip = enfold::blend(hand.grip, origin * grip, closed[i]);
            gestures::Curls curls;
            for (int f = 0; f < 5; ++f) for (int j = 0; j < 3; ++j) curls.at[f][j] = float(aimed.bends[i].curls.at[f][j] * closed[i]);
            gestures::imagine_joints(hand, i == 0, nullptr, &curls);
            gestures::resize(hand, panel.settings.hands / 100.0);
            continue;
        }
        const cam::Vec3 o = cam::scale(shown_offset[i], 1 / player_size());
        move(frame.hands[i], {origin.at(0, 0) * o.x + origin.at(0, 1) * o.y + origin.at(0, 2) * o.z, origin.at(1, 0) * o.x + origin.at(1, 1) * o.y + origin.at(1, 2) * o.z, origin.at(2, 0) * o.x + origin.at(2, 1) * o.y + origin.at(2, 2) * o.z});
        lay_fingers(i, felt[i], frame.hands[i]);
    }
}

// Ce que chaque oeil voit de la visee des armes tenues, pour les essais.
void tell_sights(Log log) {
    for (const auto& arm : aims) if (arm.id) for (int eye = 0; eye < 2; ++eye) {
        const parts::Hold hold = item_hold(arm.id);
        const cam::Vec3 look = hand::position(at_rest(frame.eyes[eye].pose)), seen = limb::apply(cam::rigid_inverse(arm.place), look);
        const Sighting sights = Sighting::through(arm.place, hold, look);
        char line[200];
        std::snprintf(line, sizeof(line), "  mire : arme %d, oeil %d, %d points, %.2f, oeil vu de l'arme (%.4f %.4f %.4f)", arm.id, eye, sights.count, sights.count ? sights.dots[0].shown : 0.0, seen.x, seen.y, seen.z);
        log(line);
    }
}

// Le milieu des yeux, et de combien la nuque est loin de sa place debout, sans le reglage de hauteur.
cam::Mat4 head_at_rest() {
    cam::Mat4 head = at_rest(frame.eyes[0].pose);
    const cam::Mat4 other = at_rest(frame.eyes[1].pose);
    for (int l = 0; l < 3; ++l) head.at(l, 3) = (head.at(l, 3) + other.at(l, 3)) / 2;
    return head;
}
cam::Vec3 off_centre() { const cam::Vec3 off = hand::minus(avatar::nape(head_at_rest()), avatar::nape({})); return {off.x, off.y - panel.settings.height / 100.0, off.z}; }

// Recentrer d'apres le corps, pas le regard : la nuque et le buste, meme si le joueur regarde sa tablette ou la barre.
void recentre_on_body(double up, const char* why, Log log) {
    const cam::Vec3 off = off_centre(), neck = avatar::nape(head_at_rest(), pack.turned()), home = avatar::nape({});
    const double a = pack.turned(), c = std::cos(a), s = std::sin(a);
    shift_origin({neck.x - c * home.x - s * home.z, up, neck.z + s * home.x - c * home.z}, a);
    pack.face(0);
    char line[160];
    std::snprintf(line, sizeof(line), "vue recentree, %s : %+.0f cm a droite, %+.0f en hauteur, %+.0f en arriere, %+.0f degres", why, off.x * 100, up * 100, off.z * 100, a * 57.29578);
    log(line);
}

// Le personnage reste sous le casque : voir Centering.
void keep_centred(Log log) {
    static Centering centering;
    const cam::Vec3 ahead = game_camera::walk_ahead();
    const auto& standing = stereo::shown_standing();
    const Centering::Output now = centering.update({off_centre(), pack.turned(), standing.posture, aimed.walking, aimed.crouch, std::hypot(ahead.x, ahead.z) > 0.05, standing.when});
    if (now.jump) recentre_on_body(now.shift.y, "poste pris", log);
    else if (cam::length(now.shift) > 0) {
        shift_origin(now.shift);
        if (standing.posture != Posture::SEATED && (now.shift.x != 0 || now.shift.z != 0)) game_camera::lend(game_camera::from_rest({now.shift.x, 0, now.shift.z}));  // assis, le personnage ne bouge pas : c'est la vue qui revient a sa place
    }
}

// Portee des bras, reglable. Pas sur l'ecran virtuel ni dans un menu : on y vise au rayon.
void lengthen_arms() {
    if ((screen_mode || menu_mode) && !game_screen) return;
    const cam::Mat4& left = frame.eyes[0].pose;
    const cam::Vec3 a = hand::position(left), b = hand::position(frame.eyes[1].pose);
    const cam::Vec3 from = reach::shoulders(cam::scale({a.x + b.x, a.y + b.y, a.z + b.z}, 0.5), {-left.at(0, 2), -left.at(1, 2), -left.at(2, 2)});
    // Un joueur assis se redresse parfois en se recentrant : il ne devient debout que nettement plus haut.
    static bool sits = false;
    if (frame.floor_known) sits = origin.at(1, 3) - frame.floor < (sits ? reach::RISEN : reach::SITTING);
    const bool sitting = panel.settings.seated == 1 || (panel.settings.seated == 0 && sits);
    for (hand::Hand& hand : frame.hands.hands) if (hand.shown()) {
        const cam::Vec3 at = hand::position(hand.grip);
        cam::Vec3 longer = reach::extend(at, from, panel.settings.arms);
        if (sitting) longer.y -= reach::deeper(from.y - at.y);
        move(hand, longer);
    }
}

// Decor et objets tenus autour des mains : une main derriere une tasse ou un barreau est cachee par lui.
void gather_solids(const hand::Pair& hands) {
    solids.clear();
    const auto add = [&](const solid::Thing& thing, cam::Vec3 at) {
        for (const solid::Triangle& t : enfold::around(thing, at, 0.17))
            for (cam::Vec3 p : {t.a, t.b, t.c}) {  // tete au repos -> espace du casque
                p = cam::scale({p.x, p.y - panel.settings.height / 100.0, p.z}, 1 / player_size());
                for (int l = 0; l < 3; ++l) solids.push_back(float(origin.at(l, 0) * p.x + origin.at(l, 1) * p.y + origin.at(l, 2) * p.z + origin.at(l, 3)));
            }
    };
    if (menu_mode) return;
    for (int i = 0; i < 2; ++i) {
        if (!hands[i].visible) continue;
        cam::Vec3 at = hand::position(aimed.wrapped[i] ? aimed.shown_grip[i] : hands[i].grip);
        for (const solid::Thing& thing : stereo::surroundings()) if (!thing.soft && !thing.clear) add(thing, at);
        if (aimed.loose[i] && aimed.in_hand[i].mesh && !aimed.in_hand[i].clear && !stereo::missed(i)) add(aimed.in_hand[i], at);
    }
}

BodyMoves moves;  // ce qui agit sur le corps du personnage
Footing footing;  // de combien ce qui le porte a tourne

// Objets portes par leur corps physique : leur donner la vitesse de la main, en plus de celle de ce qui nous porte.
double stopped[2] = {0, 0};  // metres entre l'objet et la main : un mur l'arrete
void carry_bodies(const CameraSource::Standing& standing) {
    static CarryForce forces[2];
    static CameraSource::Standing before;
    static cam::Vec3 along;       // notre vitesse dans le monde : marche, bateau
    const double dt = standing.when - before.when;
    if (dt > 0.001 && dt < 0.1) {
        const cam::Vec3 gone{std::remainder(standing.at.x - before.at.x, 1000), standing.at.y - before.at.y, std::remainder(standing.at.z - before.at.z, 1000)};
        const double k = 1 - std::exp(-dt / 0.10);
        if (cam::length(gone) < 1.2) along = {along.x + (gone.x / dt - along.x) * k, along.y + (gone.y / dt - along.y) * k, along.z + (gone.z / dt - along.z) * k};
    }
    if (dt != 0) before = standing;
    held_objects::tend(standing.at);
    for (int i = 0; i < 2; ++i) {
        const auto give = [&](cam::Vec3 speed, cam::Vec3 spin) {
            const cam::Vec3 v = game_camera::from_rest(speed), w = game_camera::from_rest(spin, true);
            return held_objects::push(i, {v.x + along.x, v.y + along.y + CarryForce::WEIGHT, v.z + along.z}, w);
        };
        if (!aimed.bodily[i]) {
            if (held_objects::holding(i)) give(forces[i].thrown(), {});  // lache : il garde l'elan de la main
            held_objects::drop(i);
            forces[i].forget();
            stopped[i] = 0;
            continue;
        }
        if (!held_objects::holding(i) && !held_objects::take(i, aimed.taken[i].at)) continue;
        cam::Mat4 there, real;
        if (!stereo::carried().places(i, there, real)) continue;
        const CarryForce::Output force = forces[i].follow(there, real, dt);
        stopped[i] = force.gap;
        give(force.speed, force.spin);
    }
}

// Ce que chaque main saisit, note au journal : « bizarre » devient lisible.
void tell_grasps(const hand::Pair& hands, Log log) {
    static unsigned long long closed_at[2] = {0, 0};
    for (int i = 0; i < 2; ++i) {  // une main qui se ferme pour rien : a quelle distance etait ce qu'elle visait ?
        const unsigned long long now = GetTickCount64();
        if (!aimed.closed[i] || menu_mode) closed_at[i] = 0;
        else if (!closed_at[i]) closed_at[i] = now;
        if (closed_at[i] == 1 || !closed_at[i] || now - closed_at[i] < 450) continue;
        closed_at[i] = 1;
        if (aimed.held[i]) continue;
        const cam::Vec3 at = hand::position(hands[i].grip);
        const solid::Touch t = solid::touch(stereo::surroundings(), at, 0.35);
        char line[200];
        std::snprintf(line, sizeof(line), "main %s : fermee sans rien saisir, en (%.2f %.2f %.2f), au plus pres a %.0f cm (objet de %.2f m, point %.2f %.2f %.2f)", i ? "droite" : "gauche", at.x, at.y, at.z,
                      t.on ? t.distance * 100 : 99, t.size, t.point.x, t.point.y, t.point.z);
        log(line);
    }
    static unsigned long long turned_at = 0;  // une cle qui ne demarre rien : a-t-elle ete tenue assez longtemps, et visee ?
    const bool turned = aimed.turning_key[0] || aimed.turning_key[1];
    if (turned && !turned_at) { turned_at = GetTickCount64(); log(("cle : tournee a fond ; " + aiming.describe()).c_str()); }
    else if (!turned && turned_at) { log(("cle : touche tenue pendant " + std::to_string(GetTickCount64() - turned_at) + " ms").c_str()); turned_at = 0; }
    static bool held[2], carried[2], ladder = false, key = false;
    if (aimed.on_ladder != ladder) { ladder = aimed.on_ladder; log(ladder ? "echelle : on grimpe" : "echelle : lachee"); }
    if (aimed.seat_key != key) { key = aimed.seat_key; if (key) log("prise tiree : touche siege"); }
    for (int i = 0; i < 2; ++i) {
        const bool carrying = stereo::carrying(i);
        if (aimed.held[i] != held[i] || carrying != carried[i] || stereo::missed(i)) {
            const solid::Touch& t = aimed.taken[i];
            const char* piece = "une piece";
            for (const parts::Visible& v : stereo::visible_parts()) if (v.id == aimed.part[i]) piece = v.model->name.c_str();
            char line[240];
            std::snprintf(line, sizeof(line), "main %s : %s%s (objet de %.2f m a %.1f cm, main a %.2f %.2f %.2f)", i ? "droite" : "gauche",
                          stereo::missed(i) ? "le jeu n'a pas pris l'objet" : carrying && !carried[i] ? "objet porte" : aimed.held[i] ? "saisit " : "lache",
                          !aimed.held[i] || carrying ? "" : aimed.hanging[i] ? "le decor" : aimed.loose[i] ? "un objet" : piece, t.size, t.distance * 100,
                          frame.hands[i].grip.at(0, 3), frame.hands[i].grip.at(1, 3), frame.hands[i].grip.at(2, 3));
            if (!stereo::missed(i) || held[i]) log(line);
        }
        held[i] = aimed.held[i];
        carried[i] = carrying;
    }
}

// Objets preferes de chaque hanche, gardes d'une partie a l'autre.
void remember_hips() {
    static int saved[2] = {-1, -1};
    const std::wstring file = folder + L"swvr_hanches.txt";
    FILE* f = nullptr;
    if (saved[0] < 0) {
        int right = 0, left = 0;
        if (!pilot && !_wfopen_s(&f, file.c_str(), L"r") && f) { if (fscanf_s(f, "%d %d", &right, &left) == 2) pack.wish(right, left); std::fclose(f); }
        saved[0] = pack.wished(0), saved[1] = pack.wished(1);
        return;
    }
    if (pilot || (saved[0] == pack.wished(0) && saved[1] == pack.wished(1))) return;
    saved[0] = pack.wished(0), saved[1] = pack.wished(1);
    if (!_wfopen_s(&f, file.c_str(), L"w") && f) { std::fprintf(f, "%d %d\n", saved[0], saved[1]); std::fclose(f); }
}

// Les etuis sont cousus a la ceinture du corps visible.
void gird() {
    const figure::Bones* const bones = stereo::dressed_bones();
    if (!bones) { pack.gird(nullptr, nullptr); return; }
    const cam::Mat4 right = figure::holster(*bones, 0), left = figure::holster(*bones, 1);
    pack.gird(&right, &left);
}

// Equipement : ce que l'inventaire du jeu contient, dans nos mains, aux hanches ou dans le sac. Avant la saisie : une main qui tient
// un equipement, qui en prend un ou qui ouvre le sac ne saisit rien d'autre.
parts::Fit fit_of(const Settings& s) { return {s.item_forward / 100.0, s.item_up / 100.0, s.item_side / 100.0, s.item_pitch / 57.29578}; }
cam::Mat4 place_in_hand(int i, const hand::Hand& hand, const parts::Model& model, int id) { return parts::carried_place(hand.grip, hand.aim, model, item_hold(id), i == 0, fit_of(panel.settings)); }
struct Equipped { ItemHands::Output does; Inventory bag; const parts::Model* model[2] = {}; int pocket[2] = {-1, -1}, space[2] = {-1, -1}; Pack::Where over[2] = {}; std::string label[2]; bool behind[2] = {false, false}; bool worn = false; bool fore[2] = {false, false}; const parts::Visible *rack[2] = {}, *shelf = nullptr; std::vector<const parts::Visible*> racks; };  // racks : supports vides ou ranger ce que tient une main ; rack : celui sous cette main
Equipped equip(Aiming::Input& input, Posture posture, Log log) {
    static bool closed[2] = {false, false}, gave[2] = {false, false};  // gave : encore fermee apres avoir donne son objet a l'autre main
    static int was_over[2] = {-1, -1};
    static ItemHands::Output before;
    Equipped out;
    out.bag = game_body::inventory();
    ItemHands::Input items;
    items.bag = out.bag;
    items.in_menu = menu_mode;
    items.seated = posture == Posture::SEATED;
    items.now = GetTickCount64();
    const double now = items.now / 1000.0;
    remember_hips();
    // Les vraies mains : une console arrete celles qu'on montre, et le buste s'y tromperait.
    const cam::Vec3 hands_at[2] = {hand::minus(hand::position(input.hands[0].grip), shown_offset[0]), hand::minus(hand::position(input.hands[1].grip), shown_offset[1])};
    pack.follow(head_at_rest(), input.hands[0].visible ? &hands_at[0] : nullptr, input.hands[1].visible ? &hands_at[1] : nullptr, now);
    gird();
    pack.sort(out.bag, before.slot);
    out.worn = out.bag.known && !menu_mode && !items.seated && posture != Posture::LADDER;
    if (!out.worn) pack.put_back();
    cam::Vec3 real[2];
    bool closes[2] = {false, false};  // vient de se fermer
    const auto buzz = [&](int i, float strength) { if (panel.settings.buzz) headset->vibrate(i, strength * panel.settings.buzz / 100); };
    for (int i = 0; i < 2; ++i) {
        const hand::Hand& hand = input.hands[i];
        const bool was = closed[i];
        closed[i] = hand.squeeze > (was ? 0.35f : 0.6f);
        closes[i] = closed[i] && !was;
        if (!closed[i]) gave[i] = false;
        items.took[i] = aimed.took[i];
        items.closed[i] = closed[i];
        items.wants[i] = reloading == i;
        items.trigger[i] = before.slot[i] >= 0 && out.bag.id[before.slot[i]] == 6 ? 0 : hand.trigger;  // celle des jumelles les met devant les yeux
        real[i] = hand::minus(hand::position(hand.grip), shown_offset[i]);  // derriere soi, une cloison arrete la main montree, pas la vraie
        if (pack.bearer() == i) {  // cette main tient le sac : il y reste tant qu'elle est fermee, meme perdue de vue un instant
            if (hand.visible && !closed[i]) { pack.put_back(); buzz(i, 0.4f); log("sac : sur le dos"); }
            continue;
        }
        if (!hand.visible || !out.worn || aimed.held[i]) continue;
        const char* const act = hand.bare ? " : pouce + index" : " : fermer la main";
        if (item_hands.holds(i)) {
            const int slot = before.slot[i];
            out.over[i] = pack.over(real[i], slot);
            items.at_belt[i] = out.over[i] != Pack::NOWHERE;
            out.space[i] = pack.space_at(real[i]);
            out.behind[i] = out.over[i] == Pack::BACK || (out.over[i] == Pack::BAG && out.space[i] < 0);
            if (items.at_belt[i]) out.label[i] = out.over[i] == Pack::BAG ? "Ouvrir la main : dans le sac" : "Ouvrir la main : ranger";
            continue;
        }
        items.pocket[i] = out.pocket[i] = pack.under(real[i], out.bag);
        if (out.pocket[i] >= 0) { out.label[i] = std::string(item_name(out.bag.id[out.pocket[i]])) + act; out.behind[i] = out.pocket[i] == Pack::LARGE; }
        else if (pack.calls_bag(real[i], out.bag)) {
            out.label[i] = std::string("Sac \xC3\xA0 dos") + act;
            out.behind[i] = true;
            if (closed[i] && !was) {
                pack.take(i, now);
                buzz(i, 0.7f);
                log(i ? "sac : dans la main droite" : "sac : dans la main gauche");
            }
        }
    }
    // Les supports vides du vehicule : une main qui tient un objet de cette taille peut l'y ranger.
    static int storing_on = 0, stored_by = 1;
    if (out.worn) for (const parts::Visible& v : input.around) if (v.part->kind == parts::RACK) {
        const bool large = v.model->name == parts::LARGE_RACK;
        const double half = large ? 0.375 : 0.125;  // le grand support fait 25 cm sur 75 : tout ce qu'il a de long compte
        const cam::Mat4 back = cam::rigid_inverse(v.place);
        // Occupe : un objet est dans sa case. Celui de la case voisine, a 25 cm, n'en est pas (partie du 29/12 : le defibrillateur n'avait plus de place).
        bool full = false, fits = false;
        for (const parts::Visible& other : input.around) if (other.part->kind == parts::ITEM) {
            const cam::Vec3 in = hand::position(back * other.place * cam::pose(0, 0, 0, 1, other.part->pivot));
            full |= std::abs(in.x) < 0.115 && std::abs(in.z) < half - 0.01 && in.y > -0.05 && in.y < 0.20;
        }
        const auto away = [&](const cam::Vec3& p) {  // d'un point au support, bord compris
            const cam::Vec3 in = hand::position(back * cam::pose(0, 0, 0, 1, p)), &a = v.part->a;
            return cam::length({in.x - a.x, in.y - a.y, in.z - (std::max)(a.z - half + 0.10, (std::min)(a.z + half - 0.10, in.z))});
        };
        for (int i = 0; i < 2 && !full; ++i) if (const int slot = before.slot[i]; item_hands.holds(i) && slot >= 0 && large == (slot == Pack::LARGE)) {
            fits = true;
            // La main, ou l'objet lui-meme : un defibrillateur se tient par sa poignee, a 15 cm de son milieu.
            double near_ = away(real[i]);
            if (const parts::Model* model = stereo::equipment(out.bag.id[slot])) near_ = (std::min)(near_, away(hand::position(place_in_hand(i, input.hands[i], *model, out.bag.id[slot]) * cam::pose(0, 0, 0, 1, cam::scale({model->lo.x + model->hi.x, model->lo.y + model->hi.y, model->lo.z + model->hi.z}, 0.5)))));
            input.racks[i] |= near_ < 0.32;
            if (!items.at_belt[i] && near_ < 0.19) { out.rack[i] = &v; items.at_rack[i] = true; out.label[i] = "Ouvrir la main : ranger"; }
        }
        if (fits) out.racks.push_back(&v);
    }
    static bool braces[2] = {false, false};  // cette main tient le garde-main de l'arme de l'autre
    for (int i = 0; i < 2; ++i) if (!closed[i] || before.slot[1 - i] < 0) braces[i] = false;
    // Une main contre l'objet que tient l'autre, par n'importe quel bout, ou contre cette main : elle peut le lui prendre.
    for (int i = 0; i < 2; ++i) {
        const int from = 1 - i, slot = before.slot[from];
        const hand::Hand &empty = input.hands[i], &full = input.hands[from];
        if (!empty.visible || !full.visible || aimed.held[i] || slot < 0 || item_hands.holds(i)) continue;
        double gap = cam::length(hand::minus(real[i], real[from])) - 0.08;
        if (const parts::Model* model = stereo::equipment(out.bag.id[slot])) {
            const cam::Mat4 place = place_in_hand(from, full, *model, out.bag.id[slot]);
            gap = (std::min)(gap, parts::apart(*model, place, hand::position(empty.grip)));
            if (empty.has_joints) for (const int joint : {int(hand::MIDDLE_PROXIMAL), int(hand::MIDDLE_TIP)}) gap = (std::min)(gap, parts::apart(*model, place, hand::position(empty.joints[joint])));
        }
        // Une arme longue : l'autre main se pose sous le canon et la dirige ; elle ne la prend que par la poignee.
        if (const parts::Hold hold = item_hold(out.bag.id[slot]); hold.fore.x != 0) if (const parts::Model* model = stereo::equipment(out.bag.id[slot])) {
            const cam::Vec3 fore = hand::position(place_in_hand(from, full, *model, out.bag.id[slot]) * cam::pose(0, 0, 0, 1, hold.fore));
            const double off = cam::length(hand::minus(real[i], fore));
            const bool braced = braces[i];
            braces[i] = closed[i] && (braces[i] ? off < Firearm::STAYS : closes[i] && off < Firearm::FORE);
            if (braces[i] && !braced) buzz(i, 0.5f), log("arme : tenue a deux mains");
            if (braces[i]) { out.fore[i] = true; continue; }
            if (off < Firearm::FORE) { out.label[i] = "Fermer la main : tenir \xC3\xA0 deux mains"; continue; }
        }
        items.meets[i] = gap < (aimed.touching[i] ? 0.03 : 0.14);  // deux manettes ne s'approchent guere plus ; mais deja sur un barreau ou une poignee : c'est elle qu'il veut
        if (closes[i] && gap < 0.5) { char line[120]; std::snprintf(line, sizeof(line), "equipement : main %s fermee a %.0f cm de l'objet de l'autre main%s", i ? "droite" : "gauche", gap * 100, aimed.touching[i] ? ", contre le decor" : ""); log(line); }
        if (items.meets[i]) out.label[i] = std::string(item_name(out.bag.id[slot])) + (empty.bare ? " : pouce + index" : " : fermer la main");
    }
    for (int i = 0; i < 2; ++i) if (out.rack[i] && item_hands.holds(i) && closed[i]) storing_on = out.rack[i]->id, stored_by = i;
    out.does = item_hands.update(items);
    if (out.does.event != ItemHands::Output::NONE) {
        static const char* const what[] = {"", "n'est plus en main", "refuse par le jeu, retour a la ceinture", "sorti par le jeu, dans la main", "pris par erreur a cote, a rendre"};
        log(("equipement : case " + std::to_string(out.does.about) + ", " + what[out.does.event]).c_str());
    }
    static cam::Vec3 storing_at;
    if (out.does.racking >= 0) for (const parts::Visible& v : input.around) if (v.id == storing_on) {
        storing_at = Grasp::into_rack(v, input.around, input.player_eyes);
        out.shelf = &v;
        if (out.does.store) input.store = &storing_at, input.storing = stored_by;
    }
    static int racking = -1;
    if (out.does.racking != racking) {
        if (racking >= 0) log(out.bag.id[racking] ? "equipement : le jeu ne le range pas sur ce support" : "equipement : range sur son support");
        racking = out.does.racking;
    }
    for (int i = 0; i < 2; ++i) {
        if (out.does.pulled[i] && items.meets[i]) gave[1 - i] = true;
        const int place = out.behind[i] ? 100 : out.space[i] >= 0 ? 200 + out.space[i] : out.over[i] != Pack::NOWHERE ? 300 + int(out.over[i]) : out.rack[i] ? 400 + out.rack[i]->id : out.pocket[i];  // un cran a chaque place que la main survole
        if (place >= 0 && place != was_over[i] && !out.does.pulled[i]) buzz(i, 0.25f);
        was_over[i] = place;
        if (out.does.stowed[i]) pack.stow(before.slot[i], out.over[i], out.space[i]);
        if (out.does.pulled[i] || out.does.stowed[i]) {
            static const char* const names[] = {"", "hanche droite", "hanche gauche", "sac", "dos"};
            buzz(i, 0.6f);
            log((std::string(out.does.pulled[i] ? "equipement : prend la case " + std::to_string(out.does.slot[i]) : std::string("equipement : range, ") + names[out.over[i]]) + ", main " + (i ? "droite" : "gauche")).c_str());
        }
        if (const int slot = out.does.slot[i]; slot >= 0) out.model[i] = stereo::equipment(out.bag.id[slot]);
        input.armed[i] = out.does.slot[i] >= 0;
    }
    for (int i = 0; i < 2; ++i) if (out.does.slot[i] >= 0 || pack.bearer() == i || gave[i] || out.fore[i]) input.hands[i].squeeze = 0;  // cette main ne saisit rien d'autre
    before = out.does;
    return out;
}

// L'arme en main : tenue a deux mains, visee par sa mire, cabree par le recul, rechargee en y portant ses munitions. Avant la visee. Vrai : recharger.
bool hold_weapon(Aiming::Input& input, const Equipped& worn, Log log) {
    int hand_ = -1, id = 0;
    for (int i = 1; i >= 0; --i) if (const int slot = worn.does.slot[i]; slot >= 0 && !menu_mode && worn.model[i] && item_hold(worn.bag.id[slot]).weapon && (hand_ < 0 || worn.bag.chosen == slot)) hand_ = i, id = worn.bag.id[slot];
    const double now = GetTickCount64() / 1000.0;
    if (hand_ < 0) { firearm.fired(0, 0, false, now); reloading = -1; return false; }
    const int slot = worn.does.slot[hand_], other = 1 - hand_;
    const parts::Hold hold = item_hold(id);
    const parts::Model& model = *worn.model[hand_];
    hand::Hand& hand = input.hands[hand_];
    if (worn.fore[other]) hand.aim = Firearm::steered(hand.aim, place_in_hand(hand_, hand, model, id), hold, hand::position(hand.grip), hand::position(input.hands[other].grip));
    // Un coup : elle se cabre dans la main, et la main avec elle.
    if (firearm.fired(id, worn.bag.count[slot], worn.fore[other], now)) {
        if (panel.settings.buzz) for (int i = 0; i < 2; ++i) if (i == hand_ || worn.fore[i]) headset->vibrate(i, 1.0f * panel.settings.buzz / 100, 0, 0.06f);
        log(("arme : un coup part, reste " + std::to_string(worn.bag.count[slot])).c_str());
    }
    const auto climb = [&](hand::Hand& h, double scale) {
        const cam::Vec3 at = hand::position(h.grip), axis{h.aim.at(0, 0), h.aim.at(1, 0), h.aim.at(2, 0)}, back{h.aim.at(0, 2), h.aim.at(1, 2), h.aim.at(2, 2)};
        const double a = firearm.climbs() / 2, k = std::sin(a);
        const cam::Vec3 slides = cam::scale(back, firearm.recoils() * scale);
        const cam::Mat4 way = cam::pose(0, 0, 0, 1, {at.x + slides.x, at.y + slides.y, at.z + slides.z}) * cam::pose(axis.x * k, axis.y * k, axis.z * k, std::cos(a), {}) * cam::pose(0, 0, 0, 1, cam::scale(at, -1));
        h.grip = way * h.grip, h.aim = way * h.aim;
        for (cam::Mat4& joint : h.joints) joint = way * joint;
    };
    if (firearm.climbs() > 0.002) climb(hand, 1), climb(frame.hands[hand_], 1 / player_size());
    // La balle suit la ligne de mire, pas le poing.
    const cam::Mat4 place = place_in_hand(hand_, hand, model, id);
    const cam::Vec3 sight = hand::position(place * cam::pose(0, 0, 0, 1, hold.sight));
    input.shoots = true;
    hand.aim.at(0, 3) = sight.x, hand.aim.at(1, 3) = sight.y, hand.aim.at(2, 3) = sight.z;
    // Ses munitions contre elle : recharger. Le jeu ne recharge que l'arme sortie.
    const int brings = worn.does.slot[other];
    const bool ammo = brings >= 0 && worn.bag.id[brings] == ammo_of(id);
    const bool was = reloading >= 0, asks = firearm.loads(ammo, ammo ? parts::apart(model, place, hand::position(input.hands[other].grip)) : 9, now);
    reloading = asks ? hand_ : -1;
    if (asks && !was) log("arme : recharger");
    static double out_since = 0;
    if (worn.bag.chosen != slot) out_since = now;
    const bool presses = asks && now - out_since > 0.40;
    if (presses && now - out_since > 0.60) firearm.loaded();
    return presses;
}

// Ce que les objets tenus demandent de plus qu'un clic : regarder dans les jumelles, piloter a la telecommande.
void use_tools(const Aiming::Input& input, const Equipped& worn, const hand::Hand (&sticks)[2], Log log) {
    constexpr int GLASSES = 6, NIGHT_GLASSES = 17, REMOTE = 21;
    const auto held = [&](int i) { const int slot = worn.does.slot[i]; return slot >= 0 && !menu_mode ? worn.bag.id[slot] : 0; };
    Spyglass::Input look;
    look.now = GetTickCount64() / 1000.0;
    for (int i = 0; i < 2; ++i) if (const int id = held(i); (id == GLASSES || id == NIGHT_GLASSES) && worn.model[i] && input.hands[i].visible && !look.held) {
        const parts::Model& m = *worn.model[i];
        const hand::Hand& hand = input.hands[i];
        const cam::Vec3 a = hand::position(at_rest(frame.eyes[0].pose)), b = hand::position(at_rest(frame.eyes[1].pose));
        look.held = true;
        look.middle = hand::position(place_in_hand(i, hand, m, id) * cam::pose(0, 0, 0, 1, cam::scale({m.lo.x + m.hi.x, m.lo.y + m.hi.y, m.lo.z + m.hi.z}, 0.5)));
        look.axis = {-hand.aim.at(0, 2), -hand.aim.at(1, 2), -hand.aim.at(2, 2)};
        look.eyes = cam::scale({a.x + b.x, a.y + b.y, a.z + b.z}, 0.5);
        look.ahead = {-input.head.at(0, 2), -input.head.at(1, 2), -input.head.at(2, 2)};
        look.pressed = id == GLASSES && hand.trigger > 0.5f;
        look.stick = remote >= 0 ? 0 : sticks[1].stick_y;
    }
    for (int i = 0; i < 2; ++i) tools_out[i] = held(i);
    const bool was = spyglass.raised();
    spyglass.update(look);
    if (spyglass.raised() != was) log(was ? "jumelles : baissees" : "jumelles : devant les yeux");

    // La telecommande : sa gachette prend ou rend la main sur l'engin regle sur la meme frequence. Les deux sticks sont alors ses quatre axes.
    const int had = remote;
    remote = -1;
    for (int i = 0; i < 2; ++i) if (held(i) == REMOTE && worn.bag.on[worn.does.slot[i]]) remote = i;
    if (remote != had) {
        log(remote < 0 ? "telecommande : rend la main" : "telecommande : prend la main sur l'engin");
        if (panel.settings.buzz && (remote >= 0 || held(had) == REMOTE)) headset->vibrate(remote >= 0 ? remote : had, (remote < 0 ? 0.4f : 0.8f) * panel.settings.buzz / 100);
    }
    if (remote < 0) return;
    aimed.walking = aimed.slow = false;
    aimed.by_keys = true;
    aimed.walk = {};
    aimed.move_x = sticks[0].stick_x, aimed.move_y = sticks[0].stick_y;
    aimed.pedals = sticks[1].stick_x, aimed.throttle = sticks[1].stick_y;
}

// Le jeu ne tient qu'un equipement ; l'autre main, les hanches et le sac sont dessines par nous.
// Le corps du personnage suit la tete et les mains telles qu'on les montre : collees sur leur prise, arretees par un mur.
void dress(Posture posture) {
    avatar::Wish body;
    body.shown = panel.settings.body && (!menu_mode || game_screen) && !spyglass.looking();
    const cam::Mat4 other = at_rest(frame.eyes[1].pose), trunk = pack.body();
    body.head = at_rest(frame.eyes[0].pose);
    for (int l = 0; l < 3; ++l) body.head.at(l, 3) = (body.head.at(l, 3) + other.at(l, 3)) / 2;
    body.turned = std::atan2(trunk.at(0, 2), trunk.at(2, 2));
    for (int i = 0; i < 2; ++i) {
        const hand::Hand& hand = frame.hands[i];
        body.hand[i] = hand.shown();
        if (!body.hand[i]) continue;
        for (int j = 0; j < hand::JOINT_COUNT; ++j) body.joints[i][j] = at_rest(hand.joints[j]);
        body.wrist[i] = body.joints[i][hand::WRIST];
    }
    body.fingers = panel.settings.skin != 0;
    if (panel.busy()) body.gloved[panel.hand()] = true;  // les menus sont dessines par-dessus le jeu, et la cacheraient
    if (panel.in_front()) body.gloved[1] = true;
    body.posture = posture;
    body.pack = pack.bearer() < 0 && posture != Posture::SEATED;
    // Sa vitesse dans l'eau, adoucie : les vagues ne font pas battre tout le corps.
    static cam::Vec3 swims;
    static double swam_at = 0;
    body.now = stereo::shown_standing().when;
    body.moved = footing.slid().by, body.spun = footing.slid().spun;
    const double k = 1 - std::exp(-(std::min)(0.1, body.now - swam_at) / 0.35);
    swam_at = body.now;
    cam::Vec3 speed;
    if (game_body::Now now; posture == Posture::SWIMMING && game_body::now(now)) speed = game_camera::to_rest(now.speed);
    swims = {swims.x + (speed.x - swims.x) * k, swims.y + (speed.y - swims.y) * k, swims.z + (speed.z - swims.z) * k};
    body.swims = swims;
    stereo::dress(body);
}

// La tablette, fixee sur l'avant-bras gauche : l'affichage du jeu, les menus, la carte. Elle ne s'allume que si on la regarde.
struct Tablet { bool there = false, read = false; cam::Mat4 place, straps, real; } tablet;  // place : son ecran ; real : le meme, dans l'espace du casque
cam::Mat4 in_headset(cam::Mat4 rest) {  // l'inverse de at_rest
    for (int l = 0; l < 3; ++l) rest.at(l, 3) = (rest.at(l, 3) - (l == 1 ? panel.settings.height / 100.0 : 0)) / player_size();
    return origin * rest;
}
void locate_tablet() {
    const hand::Hand& left = frame.hands[0];
    tablet.there = panel.settings.display && !framed && (!screen_mode || game_screen) && left.shown();
    if (!tablet.there) { tablet.read = false; return; }
    const cam::Mat4 wrist = at_rest(left.joints[hand::WRIST]), eyes = at_rest(frame.eyes[0].pose), trunk = pack.body();
    const avatar::Body* const body = stereo::dressed();
    const double grown = body ? body->size : 1;  // assis, le corps est un peu plus grand, manches comprises
    const avatar::Arm arm = body ? avatar::reach(body->chest, &wrist, -1, grown) : avatar::guess(eyes, std::atan2(trunk.at(0, 2), trunk.at(2, 2)), wrist, -1);
    // Elle se lit la main a droite, sur le dessus de l'avant-bras, et tourne avec lui seul.
    const cam::Vec3 along = hand::minus(arm.wrist, arm.elbow), right = cam::scale(along, 1 / (std::max)(1e-3, cam::length(along))), out = arm.dorsal, up = cam::cross(out, right);
    const double size = panel.settings.hands / 100.0, open = (panel.width() - PlayerPanel::CLOSED) / (PlayerPanel::OPENED - PlayerPanel::CLOSED);
    cam::Mat4 forearm = cam::pose(0, 0, 0, 1, arm.wrist);
    forearm.at(0, 0) = right.x, forearm.at(1, 0) = right.y, forearm.at(2, 0) = right.z;
    forearm.at(0, 1) = up.x, forearm.at(1, 1) = up.y, forearm.at(2, 1) = up.z;
    forearm.at(0, 2) = out.x, forearm.at(1, 2) = out.y, forearm.at(2, 2) = out.z;
    // D'un bloc avec la main ; ce que le coude y ajoute est lisse : un ecran se lit mal s'il tremble.
    static cam::Mat4 held;
    static double held_at = 0;
    const double now = GetTickCount64() / 1000.0, dt = now - held_at;
    held_at = now;
    const cam::Mat4 on_wrist = cam::rigid_inverse(wrist) * forearm;
    held = dt > 0.2 ? on_wrist : enfold::blend(held, on_wrist, 1 - std::exp(-dt / 0.08));
    const auto on_arm = [&](double back, double over) { return wrist * held * cam::pose(0, 0, 0, 1, {-back * size, 0, over * size}); };
    const double over = (figure::forearm(0.105) * grown + 0.013) / size;
    cam::Mat4 fitted;
    for (int k = 0; k < 3; ++k) fitted.at(k, k) = grown;
    tablet.straps = on_arm(0.105, over) * fitted;
    tablet.place = on_arm(0.105 + 0.015 * open, over + 0.022 * open);  // ouverte, elle va du poignet au coude, un peu au-dessus de lui : il est plus epais
    const cam::Vec3 seen = hand::minus(hand::position(eyes), hand::position(tablet.place)), ahead{-eyes.at(0, 2), -eyes.at(1, 2), -eyes.at(2, 2)};
    const double far_ = (std::max)(1e-3, cam::length(seen)), faces = (seen.x * tablet.place.at(0, 2) + seen.y * tablet.place.at(1, 2) + seen.z * tablet.place.at(2, 2)) / far_, looks = -cam::dot(seen, ahead) / far_;
    tablet.read = faces > (tablet.read ? 0.25 : 0.45) && looks > (tablet.read ? 0.60 : 0.78) && far_ < 0.9;
    tablet.real = in_headset(tablet.place);
}

// Elle vibre s'il y a du nouveau.
void run_tablet() {
    static int most = 0;
    static ULONGLONG since = 0;
    locate_tablet();  // la main est maintenant ou on la montre : allongee, arretee par un mur, collee sur sa prise
    if (tablet.there) panel.carry(tablet.real);
    const bool chosen = panel.settings.display && !menu_mode, read = tablet.read;
    stereo::wrist(chosen, read && panel.width() < PlayerPanel::CLOSED * 1.1, panel.settings.display == 1, tablet.place);
    const int notices = stereo::notices();
    const ULONGLONG now = GetTickCount64();
    if (!chosen || notices >= most) {
        if (chosen && notices > most && most && !read && panel.settings.buzz) headset->vibrate(0, 0.6f * panel.settings.buzz / 100);
        most = notices;
        since = now;
    } else if (now - since > 5000) most = notices;  // une icone clignote parfois
}

struct Ring { cam::Mat4 place; double radius; bool hot; double shown; };
std::vector<Ring> rings;            // places a marquer dans cette image, espace du casque
void show_equipment(const Equipped& worn, const cam::Mat4 (&places)[2], const hand::Pair& hands) {
    std::vector<const parts::Model*> owned;
    std::vector<stereo::Shown> others;
    rings.clear();
    stereo::Shown active;
    gird();  // le corps vient d'etre pose pour cette image
    if (pack.bearer() >= 0) pack.carry(hands[pack.bearer()].grip, hand::position(at_rest(frame.eyes[0].pose)), GetTickCount64() / 1000.0);
    const double unfolded = (std::max)(0.05, pack.unfolded(GetTickCount64() / 1000.0));
    const cam::Mat4 bag = pack.bag_place(), folded = cam::rigid_inverse(bag);
    cam::Mat4 grows;  // le sac grandit depuis son centre
    for (int k = 0; k < 3; ++k) grows.at(k, k) = unfolded;
    const auto in_bag = [&](const cam::Mat4& m) { return bag * grows * folded * m; };
    const auto held_by = [&](int slot) { return worn.does.slot[0] == slot ? 0 : worn.does.slot[1] == slot ? 1 : -1; };
    // Un rond n'apparait que si une main approche de la place : il s'ouvre, puis se colore quand elle y est.
    static const cam::Mat4 HOLSTER_RING = cam::pose(std::sin(-0.785398), 0, 0, std::cos(0.785398), {0, 0.012, 0});  // a plat sur le bord de l'etui
    static double opened[2 + Pack::SPACES] = {}, drawn_at = 0;
    const double now = GetTickCount64() / 1000.0, turn = 1 - std::exp(-(std::max)(0.0, (std::min)(0.1, now - drawn_at)) / 0.07);
    drawn_at = now;
    const auto ring = [&](int which, const cam::Mat4& seat, double near_, double far_, int slot, Pack::Where here, int space) {
        // Une main vide revele les places ou il y a quelque chose a prendre ; une main qui tient un objet, toutes celles ou le poser, et de plus loin.
        bool called = false;
        for (int i = 0; i < 2; ++i) if (const bool full = worn.does.slot[i] >= 0; hands[i].visible && !aimed.held[i] && pack.bearer() != i && (full || slot >= 0))
            called |= cam::length(hand::minus(hand::minus(hand::position(hands[i].grip), shown_offset[i]), hand::position(seat))) < (full ? far_ : near_);
        double& open = opened[which];
        open += ((called ? 1 : 0) - open) * turn;
        if (open < 0.05) return;
        const bool hot = (slot >= 0 && (worn.pocket[0] == slot || worn.pocket[1] == slot)) || (here != Pack::BAG ? worn.over[0] == here || worn.over[1] == here : worn.space[0] == space || worn.space[1] == space);
        rings.push_back({in_headset(seat), (space < 0 ? 0.060 : 0.050) / player_size(), hot, open});
    };
    run_tablet();
    if (tablet.there) {
        cam::Mat4 size;
        size.at(0, 0) = size.at(1, 1) = panel.width() * player_size();
        others.push_back({&harness::tablet(), tablet.place * size});
        others.push_back({&harness::straps(), tablet.straps});
    }
    if (worn.worn) for (int side = 0; side < 2; ++side) ring(side, pack.hip_seat(side) * HOLSTER_RING, Pack::REACH + 0.025, Pack::STOW + 0.16, pack.hip(side), side ? Pack::LEFT_HIP : Pack::RIGHT_HIP, -1);
    if (worn.worn && pack.bearer() >= 0) {
        others.push_back({&harness::bag(), in_bag(bag)});
        for (int k = 0; k < Pack::SPACES; ++k) ring(2 + k, in_bag(pack.space_seat(k)), Pack::SPACE_REACH + 0.03, 0.26, pack.space(k), Pack::BAG, k);
    }
    // Et sur les supports vides du vehicule, a plat sur chacun : des qu'on tient l'objet, pour savoir ou le rapporter. Ceux a plus de deux pas ne se montrent pas.
    static double lit[8] = {};
    for (size_t k = 0; k < std::size(lit); ++k) {
        const parts::Visible* const v = k < worn.racks.size() ? worn.racks[k] : nullptr;
        double closest = 9;
        if (v) for (int i = 0; i < 2; ++i) if (worn.does.slot[i] >= 0) closest = (std::min)(closest, cam::length(hand::minus(hand::position(hands[i].grip), hand::position(v->place * cam::pose(0, 0, 0, 1, v->part->a)))));
        lit[k] += ((closest < 1.6 ? 1 : 0) - lit[k]) * turn;
        if (!v || lit[k] < 0.05) continue;
        const cam::Mat4 flat = v->place * cam::pose(0, 0, 0, 1, v->part->a) * cam::pose(std::sin(-0.785398), 0, 0, std::cos(0.785398), {});
        rings.push_back({in_headset(flat), (v->model->name == parts::LARGE_RACK ? 0.150 : 0.090) / player_size(), worn.rack[0] == v || worn.rack[1] == v, lit[k]});
    }
    const auto place_of = [&](int slot, const parts::Model& lying, cam::Mat4& out) {  // ou se montre cet objet ; faux : dans le sac ferme, ou dans le dos
        if (slot == Pack::LARGE) { out = Pack::lay_on_back(pack.back_seat(), lying.lo, lying.hi); return worn.worn; }
        for (int side = 0; side < 2; ++side) if (pack.hip(side) == slot) { out = Pack::lay_in_holster(pack.hip_seat(side), lying.lo, lying.hi); return true; }
        for (int k = 0; k < Pack::SPACES && pack.bearer() >= 0; ++k) if (pack.space(k) == slot) { out = in_bag(Pack::lay_in_space(pack.space_seat(k), k, lying.lo, lying.hi)); return true; }
        return false;
    };
    for (int slot = 0; slot < Inventory::OUTFIT && worn.bag.known; ++slot) {
        const parts::Model* const model = stereo::equipment(worn.bag.id[slot]);
        if (!model) continue;
        owned.push_back(model);
        cam::Mat4 seat;
        if (slot == worn.does.racking && worn.shelf) {  // il rejoint son support : deja montre dessus, le temps que le jeu l'y mette
            const parts::Model* const lying = stereo::equipment(worn.bag.id[slot], true);
            others.push_back({lying, worn.shelf->place * cam::pose(0, 0, 0, 1, {worn.shelf->part->a.x - (lying->lo.x + lying->hi.x) / 2, worn.shelf->part->a.y - lying->lo.y, worn.shelf->part->a.z - (lying->lo.z + lying->hi.z) / 2})});
        } else if (const int hand = held_by(slot); hand < 0) {
            const parts::Model* const lying = stereo::equipment(worn.bag.id[slot], true);
            if (!menu_mode && place_of(slot, *lying, seat)) others.push_back({lying, seat});
        } else if (hands[hand].visible) {
            if (slot == worn.bag.chosen && !model->opened) active = {model, places[hand]};
            else others.push_back({model, places[hand]});
        }
    }
    if (spyglass.looking()) {  // dans l'oculaire, on ne voit ni ses mains ni ce qu'elles tiennent
        others.clear();
        rings.clear();
        for (double& v : active.place.m) v = 0;
    }
    stereo::wear(owned, active, others);
}

// Donner aux gestes du corps ce qu'ils doivent savoir, puis tout noter dans la boite noire.
std::vector<solid::Wall> walls;  // parois autour du corps

// Debout, le stick freine en arrivant a une paroi puis la longe. Sans cela la vue entrait dedans, et le corps poussait le bateau.
void walls_ahead(Aiming::Input& input, const CameraSource::Standing& standing, const std::vector<solid::Thing>& things) {
    walls.clear();
    if ((standing.posture != Posture::FREE && standing.posture != Posture::AIRBORNE) || (pilot && pilot->blind)) return;
    const cam::Vec3 lead = game_camera::to_rest(game_camera::walk_ahead()), neck = cam::eyes_from_neck({0, 0, -1});
    const cam::Vec3 axis{-neck.x - lead.x, standing.body.y - standing.at.y - BodyMoves::SOLES, -neck.z - lead.z};  // des pieds, sous le cou
    walls = solid::walls_around(things, axis, BodyMoves::STEP, (std::min)(1.25, -axis.y - 0.05), BodyMoves::RADIUS + 0.30);  // accroupi, on passe sous une table
    hand::Hand& left = input.hands[0];
    if (std::hypot(left.stick_x, left.stick_y) < Stride::STILL) return;
    const double way = std::atan2(input.head.at(0, 2), input.head.at(2, 2)), s = std::sin(way), c = std::cos(way), fast = input.walk_speed;
    const cam::Vec3 wish{(c * left.stick_x - s * left.stick_y) * fast, 0, (-s * left.stick_x - c * left.stick_y) * fast};
    cam::Vec3 kept = solid::beside(walls, wish, BodyMoves::RADIUS);
    // Enjamber un boudin de 50 cm au pas de course faisait passer par-dessus bord.
    if (const double pace = cam::length(kept); standing.posture == Posture::FREE && pace > BodyMoves::CLAMBERS && solid::step_ahead(things, axis, kept) > BodyMoves::TREAD) kept = cam::scale(kept, BodyMoves::CLAMBERS / pace);
    left.stick_x = float((c * kept.x - s * kept.z) / fast);
    left.stick_y = float((-s * kept.x - c * kept.z) / fast);
}

void move_body(const CameraSource::Standing& standing, const Aiming::Input& input, Log log) {
    BodyMoves::Input in;
    in.standing = standing;
    in.head = input.head;
    for (int i = 0; i < 2; ++i) {
        const cam::Mat4& grip = input.hands[i].grip;  // la vraie main ; celle de frame est deja collee sur sa prise pour l'image, et ne descend jamais
        in.hands[i] = {input.hands[i].visible, hand::position(grip), {grip.at(0, 0), grip.at(1, 0), grip.at(2, 0)}};
    }
    const hand::Hand &left = frame.hands[0], &right = frame.hands[1];
    const Stride::Step push = menu_mode ? Stride::Step{} : Stride::shape(left.stick_x, left.stick_y);
    const double way = std::atan2(input.head.at(0, 2), input.head.at(2, 2)), s = std::sin(way), c = std::cos(way);
    in.stick = {c * push.x - s * push.y, 0, -s * push.x - c * push.y};
    in.walking = aimed.walking && !menu_mode;
    if (standing.posture == Posture::SWIMMING && !menu_mode) {
        in.kick_ahead = push.y, in.kick_aside = push.x, in.sprint = left.stick_click;
        in.rise = int(right.low) - int(right.high);  // A monte, B descend
    }
    in.walk = aimed.walk;
    in.ahead = game_camera::walk_ahead();
    in.menu = menu_mode;
    in.jump = right.low;
    in.leave = left.low;
    in.low = aimed.crouch;
    in.idle = pilot && pilot->idle;
    in.recoils = !pilot || pilot->recoils;
    in.walls = &walls;
    moves.update(in, stereo::surroundings(), aimed, log);
    // Baisse : jusqu'ou la tete peut-elle etre ? Une sphere monte depuis le corps, dans l'axe du cou, et s'arrete a ce qu'elle touche.
    const cam::Vec3 lead = game_camera::to_rest(game_camera::walk_ahead()), neck = cam::eyes_from_neck({0, 0, -1});
    const double centre = standing.body.y - standing.at.y;
    double free_ = 0.24;
    for (double y = -0.20; y < 0.42; y += 0.06) if (const solid::Touch t = solid::touch(stereo::surroundings(), {-neck.x - lead.x, centre + y, -neck.z - lead.z}, 0.13); t.on && !t.soft && !t.loose) { free_ = y - 0.10; break; }
    game_body::headroom(free_);

    Recorder::Sample note;
    note.when = standing.when;
    note.posture = int(standing.posture);
    note.author = int(moves.author());
    note.hands = int(aimed.hanging[0]) + 2 * int(aimed.hanging[1]);
    note.buttons = int(right.low) + 2 * int(right.high) + 4 * int(left.low) + 8 * int(left.high) + 16 * int(left.stick_click);
    note.menu = menu_mode;
    note.stick[0] = left.stick_x, note.stick[1] = left.stick_y, note.stick[2] = right.stick_x, note.stick[3] = right.stick_y;
    note.body = standing.body;
    if (game_body::Now now; game_body::now(now)) { note.speed = now.speed; note.body = now.at; }
    note.base = moves.base();
    note.eyes = standing.at;
    note.lead = standing.lead;
    note.head = hand::position(input.head);
    note.under = moves.under();
    note.yaw = aimed.anchor;
    note.boat_yaw = footing.heading();
    note.key = moves.key();
    note.look = aimed.anchor + std::atan2(-input.head.at(0, 2), input.head.at(2, 2));
    if (input.player) { const cam::Vec3 f = input.player->forward(); note.gaze = std::atan2(f.x, f.z); }
    note.seen = int(frame.hands[0].visible) + 2 * int(frame.hands[1].visible) + 4 * int(stereo::dressed() != nullptr) + 8 * int(tablet.there) + 16 * int(frame.hands[0].guessed) + 32 * int(frame.hands[1].guessed);
    note.kept = moves.kept();
    note.pull = aimed.pull[aimed.hanging[0] ? 0 : 1];
    if (pilot) note.mark = pilot->mark.c_str();
    static Recorder recorder(folder);
    recorder.add(note);
}

// L'etabli du jeu : les deux manettes y font ce que font une trentaine de touches.
void use_bench(HWND window, const hand::Pair& hands, Log log) {
    static ULONGLONG before = 0;
    const ULONGLONG now = GetTickCount64();
    game_body::Now body;
    const bool open = framed && (benching || game_body::now(body));  // a l'accueil, il n'y a pas de personnage ; ensuite, plus personne ne le suit
    if (open != benching) { benching = open; workshop = {}; log(open ? "etabli : ouvert, les deux manettes y travaillent" : "etabli : ferme"); }
    if (!open || panel.open()) { before = now; game_input::build(window, nullptr); return; }
    Workshop::Input in;
    for (int i = 0; i < 2; ++i) (i ? in.right : in.left) = {hands[i].stick_x, hands[i].stick_y, hands[i].squeeze > 0.5f, hands[i].low, hands[i].stick_click, hands[i].trigger > 0.5f};
    in.list = pointer.shown && stereo::crowd(pointer.x, pointer.y) >= 12;
    in.seconds = double(now - before) / 1000;
    before = now;
    const Workshop::Output out = workshop.update(in);
    game_input::build(window, &out);
}

void command_game(HWND window, Log log) {
    std::vector<cam::Vec3> points;
    std::vector<double> clearance;
    if (stereo::probed(points, clearance)) aiming.measured(points, clearance);
    Aiming::Input input;
    const Settings& chosen = panel.settings;
    input.hands = frame.hands;
    panel.silence(input.hands);
    hand::Pair commands = input.hands;
    for (hand::Hand& hand : input.hands.hands) {
        hand.grip = at_rest(hand.grip);
        hand.aim = at_rest(hand.aim);
        for (cam::Mat4& joint : hand.joints) joint = at_rest(joint);
    }
    // Le decor arrete les mains. Une main accrochee reste sur sa prise ; une main fermee sur un objet peut y entrer.
    const std::vector<solid::Thing>& things = stereo::surroundings();
    std::vector<cam::Vec3> felt;
    const cam::Vec3 eyes = hand::position(at_rest(frame.eyes[0].pose));
    for (int i = 0; i < 2; ++i) {
        hand::Hand& hand = input.hands[i];
        if (!hand.visible) { bodies[i].forget(); shown_offset[i] = {}; continue; }
        felt.push_back(hand::position(hand.grip));
        cam::Vec3 offset = bodies[i].solve(hand, things, aimed.held[i] || menu_mode || !panel.settings.solid, &eyes);
        felt.push_back({felt.back().x + offset.x, felt.back().y + offset.y, felt.back().z + offset.z});
        if (aimed.hanging[i]) offset = {-aimed.pull[i].x, -aimed.pull[i].y, -aimed.pull[i].z};
        if (aimed.held[i] && !aimed.loose[i]) bodies[i].resume_from(aimed.wrapped[i] ? hand::position(aimed.shown_grip[i]) : cam::Vec3{felt.back().x, felt.back().y, felt.back().z});
        shown_offset[i] = offset;
        input.pushed[i] = bodies[i].pushed();
        if (aimed.hanging[i]) continue;  // la saisie, elle, mesure de combien la vraie main tire
        move(hand, offset);
    }
    felt.push_back({0, -Footing::FEET, 0});
    felt.push_back({0, -0.65, 0});  // et ce qui arrete le corps
    if (moves.edge()) felt.push_back(*moves.edge());
    if (moves.foothold()) felt.push_back(*moves.foothold());
    if (aimed.crouch) felt.push_back({0, 0.25, 0});  // et ce qui est au-dessus de la tete
    stereo::feel(felt);
    input.things = &things;
    input.carried = footing.turned(things);
    input.head = at_rest(frame.eyes[0].pose);
    input.snap = chosen.snap / 57.29578;
    input.turn_speed = chosen.turn_speed / 100.0;
    input.walk_speed = chosen.walk / 10.0;
    input.walk_ahead = game_camera::walk_ahead();
    input.can_walk = game_keys::ready(log);
    cam::GameCamera player;
    if (game_camera::player(player)) { input.player = &player; input.player_eyes = game_camera::player_eyes(); }
    const CameraSource::Standing& standing = stereo::shown_standing();
    static cam::Vec3 stood;
    const cam::Vec3 drift = footing.drift();
    input.lead = standing.lead;
    input.posture = standing.posture;
    input.moved = game_camera::to_rest({standing.at.x - stood.x - drift.x, standing.at.y - stood.y - drift.y, standing.at.z - stood.z - drift.z});
    if (cam::length(input.moved) > 1.2) input.moved = {};  // reapparition, chargement
    stood = standing.at;
    input.steep = game_camera::steep();
    input.in_menu = menu_mode;
    input.hold_view = number_entry;
    input.now = GetTickCount64();
    input.around = stereo::visible_parts();
    input.world = stereo::world_places();
    static const Grasp::Movable movable = held_objects::find;
    input.movable = &movable;
    for (int i = 0; i < 2; ++i) {
        input.carrying[i] = stereo::carrying(i);
        // Expulse par la physique du jeu, ou parti hors de vue : ne pas montrer un objet fantome dans la main.
        // Le jeu le tient dans l'axe du regard, vers 2 m, ou contre ce qui l'arrete en chemin.
        const cam::Vec3 off = hand::minus(stereo::carried().real_place(i), input.player_eyes), way = hand::minus(hand::position(input.hands[i].grip), input.player_eyes);
        const double along = cam::dot(off, way) / (std::max)(1e-6, cam::dot(way, way));
        const bool astray = input.carrying[i] && aimed.bodily[i] ? stopped[i] > 0.6 : input.carrying[i] && aimed.held[i] && (cam::length(hand::minus(off, cam::scale(way, along))) > 1.2 || along < 0 || cam::length(off) > 3.5 || stereo::carried().unseen(i) > 90);
        input.carried_at[i] = stereo::carried().real_place(i);
        static unsigned long long strayed_at[2] = {0, 0};
        if (!astray) strayed_at[i] = 0; else if (!strayed_at[i]) strayed_at[i] = input.now;
        input.missed[i] = stereo::missed(i) || (astray && input.now - strayed_at[i] > 700);
    }
    if (panel.pressed_key() == 0x21) input.hands[0].low = true;  // « Quitter le poste » : comme le bouton X
    if (standing.posture == Posture::SWIMMING) input.hands[0].stick_x = input.hands[0].stick_y = 0, input.hands[1].high = false;  // a la nage, le stick et les boutons sont pour Swim
    // Baisse sous un obstacle, il veut se relever : marcher, comme avec le stick, vers la ou il tenait debout.
    if (const cam::Vec3 home = moves.homeward(); cam::length(home) > 0 && !menu_mode && std::hypot(input.hands[0].stick_x, input.hands[0].stick_y) < 0.15f) {
        const double way = std::atan2(input.head.at(0, 2), input.head.at(2, 2)), s = std::sin(way), c = std::cos(way), k = (std::min)(0.8, 0.35 + 2 * cam::length(home)) / cam::length(home);
        input.hands[0].stick_x = float(k * (c * home.x - s * home.z));
        input.hands[0].stick_y = float(k * (-s * home.x - c * home.z));
    }
    const hand::Hand sticks[2] = {input.hands[0], input.hands[1]};
    if (remote >= 0) for (hand::Hand& hand : input.hands.hands) hand.stick_x = hand.stick_y = 0;  // ils pilotent l'engin, pas le joueur
    walls_ahead(input, standing, things);
    const Equipped worn = equip(input, standing.posture, log);
    const bool reloads = hold_weapon(input, worn, log);
    // Le palonnier peut partager sa touche avec « prendre » (E) : pendant qu'il telecommande, le personnage regarde en l'air, ou rien ne se prend.
    // Sinon, main au-dessus d'un support, le jeu y rangeait la telecommande.
    // Le palonnier d'un poste aussi : d'abord lever les yeux, ensuite appuyer.
    static unsigned long long pedals_since = 0;
    input.sky = remote >= 0 || pedals_since;
    // Le jeu compte la souris en fraction de sa fenetre : quand elle change de taille, au retour d'un menu, le premier mouvement fait sauter le regard, de 16
    // degres le 30/12. Le provoquer tout de suite, et repartir de la, plutot que de le decouvrir en prenant un objet.
    static SIZE sized{};
    static unsigned long long jolted_at = 0;
    if (RECT area{}; !menu_mode && GetClientRect(window, &area) && (area.right != sized.cx || area.bottom != sized.cy)) {
        sized = {area.right, area.bottom};
        jolted_at = input.now;
        game_input::look(window, 2, 2);
    }
    input.jolted = input.now - jolted_at < 200;
    aimed = aiming.update(input, log);
    if (!aimed.at_helm || aimed.pedals == 0 || !game_input::pedals_grab()) pedals_since = 0;
    else if (!pedals_since) pedals_since = input.now;
    if (pedals_since && input.now - pedals_since < 250) aimed.pedals = 0;
    if (remote >= 0) aimed.active = false;
    aimed.second = reloads;
    use_tools(input, worn, sticks, log);
    if (aimed.passed >= 0) {
        held_objects::pass(1 - aimed.passed, aimed.passed);
        stereo::pass_object(1 - aimed.passed, aimed.passed, input.hands[aimed.passed].grip);
        log(aimed.passed ? "objet : passe dans la main droite" : "objet : passe dans la main gauche");
    }
    static Crouch crouch;
    aimed.crouch = crouch.update(input.hands[1].high, !menu_mode, input.hands[1].low, standing.posture);
    game_camera::walk(aimed.walking && !menu_mode, aimed.walk, moves.base(), moves.owns() || standing.posture == Posture::SWIMMING || standing.posture == Posture::SEATED);
    stereo::move_parts(aimed.motions);
    tell_grasps(input.hands, log);
    // Une main vient d'actionner un pave numerique : le jeu va demander un nombre.
    for (int i = 0; i < 2; ++i) if (aimed.grab[i]) for (const parts::Visible& v : input.around)
        if (v.model->name.find("keypad") != std::string::npos && cam::length(hand::minus(hand::position(input.hands[i].grip), hand::position(v.place))) < 0.35) { keypad_until = input.now + 1500; keypad_large = v.model->name.find("large") != std::string::npos; }
    gather_solids(input.hands);
    show_hands_stopped(input.hands);
    const ItemHands::Output& carried = worn.does;
    cam::Mat4 places[2];
    HintState told_hints[2];
    for (int i = 0; i < 2; ++i) {
        const hand::Hand& hand = input.hands[i];
        aims[i].id = 0;
        if (worn.model[i]) places[i] = place_in_hand(i, hand, *worn.model[i], worn.bag.id[carried.slot[i]]);
        if (worn.model[i] && !menu_mode && hand.visible && item_hold(worn.bag.id[carried.slot[i]]).weapon) aims[i] = {worn.bag.id[carried.slot[i]], places[i]};
        if (!menu_mode) hold_item(i, worn.model[i], cam::rigid_inverse(hand.grip) * places[i], frame.hands[i]);
        if (pack.bearer() == i && frame.hands[i].visible && !frame.hands[i].bare) {  // le poing ferme sur la poignee du sac
            gestures::Curls fist;
            for (int f = 0; f < 5; ++f) for (float& c : fist.at[f]) c = f ? 0.72f : 0.45f;
            gestures::imagine_joints(frame.hands[i], i == 0, nullptr, &fist);
            gestures::resize(frame.hands[i], panel.settings.hands / 100.0);
        }
        told_hints[i] = {hand.bare, (aimed.touching[i] || worn.pocket[i] >= 0) && !menu_mode, carried.slot[i] >= 0, aimed.loose[i] && stereo::carrying(i), menu_mode, aimed.on_ladder && aimed.hanging[i], aimed.steering && aimed.at_helm && i == aimed.hand, aimed.turning_key[i], aimed.place[i] && !menu_mode && !aimed.held[i] ? places::hint(*aimed.place[i], hand.bare) : nullptr, worn.label[i].empty() ? nullptr : worn.label[i].c_str(), carried.slot[i] >= 0 ? item_use(worn.bag.id[carried.slot[i]]) : nullptr, worn.behind[i]};
        told_hints[i].stick = aimed.flying;
        if (aimed.at_helm && !menu_mode && remote < 0) told_hints[i].post = aimed.cockpit ? (i ? "Stick droit : gaz (haut, bas), palonnier (c\xC3\xB4t\xC3\xA9s)" : "Stick gauche : incliner l'appareil") : i ? nullptr : "Stick gauche : avancer, reculer, tourner";
        told_hints[i].below = tools_out[i] && item_hold(tools_out[i]).weapon;
        ObjectCarrier::Hold hold{aimed.loose[i], hand.grip};
        for (int k = 0; k < 3; ++k) hold.at[k] = aimed.taken[i].at[k];
        hold.origin = aimed.taken[i].origin;
        hold.settle = aimed.settle[i];
        hold.should_move = aimed.should_move[i];
        hold.physical = aimed.bodily[i];
        stereo::hold_object(i, hold);
    }
    carry_bodies(standing);
    if (pilot && pilot->listing) { static int images = 0; const std::string seen = stereo::list_interface(); if (++images > 2) { log(("interface du jeu :\n" + seen).c_str()); images = 0; pilot->listing = false; } }
    if (pilot && !pilot->record.empty()) if (FILE* file = nullptr; !_wfopen_s(&file, (folder + L"releve-" + std::wstring(pilot->record.begin(), pilot->record.end()) + L".txt").c_str(), L"w") && file) { std::fputs(stereo::body_record().c_str(), file); std::fclose(file); pilot->record.clear(); }
    if (pilot && pilot->hint) told_hints[0].touching = told_hints[1].item = true;
    dress(standing.posture);
    show_equipment(worn, places, input.hands);
    panel.hints(frame, told_hints, input.now);
    game_input::use_item(window, carried.turn, carried.use, carried.drop);
    for (int i = 0; i < 2; ++i) if (carried.owns_trigger[i] && !menu_mode) commands[i].trigger = 0;
    const cam::Vec3 were[2] = {pilot ? pilot->pose.hands[0].at : cam::Vec3{}, pilot ? pilot->pose.hands[1].at : cam::Vec3{}};
    if (pilot) for (int i = 0; i < 2; ++i) if (const Pilot::Follow& follow = pilot->follow[i]; !follow.part.empty())
        if (follow.part.rfind("mur:", 0) == 0 && input.world) {  // « mur:Lights » : cet interrupteur du monde, z vers nous
            for (const places::Switch& s : input.world->near_switches()) if (s.label == follow.part.substr(4)) {
                const cam::Vec3 c = hand::position(s.place);
                const double flat = (std::max)(0.01, std::hypot(c.x, c.z)), fx = c.x / flat, fz = c.z / flat;
                pilot->pose.hands[i].at = {c.x - fx * follow.away.z - fz * follow.away.x, c.y + follow.away.y, c.z - fz * follow.away.z + fx * follow.away.x};
                break;
            }
        } else if (follow.part.rfind("hanche", 0) == 0 || follow.part.rfind("epaule", 0) == 0 || follow.part.rfind("sac", 0) == 0) {  // « hancheD », « epauleG », « sac2 » : troisieme compartiment du sac
            const int side = follow.part.back() == 'G';
            const cam::Vec3 p = follow.part[0] == 'e' ? pack.shoulder(side) : hand::position(follow.part[0] == 'h' ? pack.hip_seat(side) : pack.space_seat(std::atoi(follow.part.c_str() + 3)));
            pilot->pose.hands[i].at = {p.x + follow.away.x, p.y + follow.away.y, p.z + follow.away.z};
        } else if (follow.part == "support") {  // le support vide le plus proche ou irait ce que tient une main ; au bord de la vue, le jeu ne dessine plus ce qu'il porte
            const parts::Visible* best = nullptr;
            for (const parts::Visible* rack : worn.racks) if (!best || cam::length(hand::minus(hand::position(rack->place), eyes)) < cam::length(hand::minus(hand::position(best->place), eyes))) best = rack;
            if (best) { const cam::Vec3 p = hand::position(best->place * cam::pose(0, 0, 0, 1, best->part->a)); pilot->pose.hands[i].at = {p.x + follow.away.x, p.y + follow.away.y, p.z + follow.away.z}; }
        } else if (follow.part == "bord") {  // le premier rebord devant soi, a cet ecart vers la droite
            double height = 0;
            for (double z = eyes.z - 0.30; z > eyes.z - 1.3; z -= 0.04) if (solid::floor_under(things, {eyes.x + follow.away.x, eyes.y + 0.7, z}, 1.6, height)) {
                pilot->pose.hands[i].at = {eyes.x + follow.away.x, height + follow.away.y, z - 0.06 + follow.away.z};
                break;
            }
        } else if (follow.part == "doigt") {  // le bout de l'index, sur l'ecran de la tablette : a droite, en haut, devant
            const cam::Vec3 to = hand::position(tablet.place * cam::pose(0, 0, 0, 1, follow.away)), tip = hand::position(at_rest(frame.hands[i].joints[hand::INDEX_TIP]));
            cam::Vec3& at = pilot->pose.hands[i].at;
            at = {at.x + 0.6 * (to.x - tip.x), at.y + 0.6 * (to.y - tip.y), at.z + 0.6 * (to.z - tip.z)};
        } else if (follow.part == "tablette") {
            const cam::Vec3 p = hand::position(tablet.place);
            pilot->pose.hands[i].at = {p.x + follow.away.x, p.y + follow.away.y, p.z + follow.away.z};
        } else if (follow.part.rfind("objet", 0) == 0) {  // « objet0.46 » : le petit objet de cette taille
            for (const solid::Thing& t : things) if (t.loose() && std::abs(t.size() - std::atof(follow.part.c_str() + 5)) < 0.006) { const cam::Vec3 p = t.center(); pilot->pose.hands[i].at = {p.x + follow.away.x, p.y + follow.away.y, p.z + follow.away.z}; }
        } else for (const auto& v : input.around) if (const size_t cut = follow.part.find('#'); v.model->name.find(follow.part.substr(0, cut)) != std::string::npos) {  // « space_seat#1 » : son second manche
            if (cut != std::string::npos && v.part != &v.model->parts[size_t(std::atoi(follow.part.c_str() + cut + 1)) % v.model->parts.size()]) continue;
            const cam::Vec3 p = hand::position(v.place * cam::pose(0, 0, 0, 1, v.part->a));
            pilot->pose.hands[i].at = {p.x + follow.away.x, p.y + follow.away.y, p.z + follow.away.z};
            break;
        }
    // Ces places sont dans le repere de la tete au repos ; la main du casque simule, par rapport au joueur dans sa piece.
    if (pilot) for (int i = 0; i < 2; ++i) if (const std::string& part = pilot->follow[i].part; !part.empty() && part != "doigt") {
        cam::Vec3& at = pilot->pose.hands[i].at;
        if (cam::length(hand::minus(at, were[i])) > 0) at = hand::minus(hand::position(in_headset(cam::pose(0, 0, 0, 1, at))), pilot->pose.place);  // sinon, pas trouvee cette fois
    }
    static ULONGLONG told = 0;
    if (pilot && GetTickCount64() - told > 400) { told = GetTickCount64(); log(aiming.describe().c_str()); tell_sights(log); { char tilt[40]; std::snprintf(tilt, sizeof(tilt), "  penche : %.0f deg", std::acos((std::max)(-1.0, (std::min)(1.0, game_camera::to_rest({0, 1, 0}).y))) * 57.29578); log(tilt); } { const Inventory& b = worn.bag; char line[160]; std::snprintf(line, sizeof(line), "  inventaire : %d %d %d %d %d %d %d %d %d, tenue %d, choisie %d, mains %d %d", b.id[0], b.id[1], b.id[2], b.id[3], b.id[4], b.id[5], b.id[6], b.id[7], b.id[8], b.id[9], b.known ? b.chosen : -1, carried.slot[0], carried.slot[1]); log(line); for (int s = 0; s < 10; ++s) if (b.id[s]) { std::snprintf(line, sizeof(line), "  case %d : %s, %d, %.0f %%, %s", s, item_name(b.id[s]), b.count[s], b.charge[s], b.on[s] ? "en marche" : "arret"); log(line); } } if (input.world) for (const places::Switch& w : input.world->near_switches()) { char line[160]; const cam::Vec3 c = hand::position(w.place); std::snprintf(line, sizeof(line), "  mur : %s (%.2f %.2f %.2f)", w.label.c_str(), c.x, c.y, c.z); log(line); } if (aimed.hanging[0] || aimed.hanging[1]) { char line[160]; std::snprintf(line, sizeof(line), "  prise : tire de %.2f / %.2f m, avance %.2f", aimed.pull[0].y, aimed.pull[1].y, aimed.move_y); log(line); } { const cam::Vec3 t = hand::position(input.hands[1].joints[hand::INDEX_TIP]); char line[100]; std::snprintf(line, sizeof(line), "  index droit (%.2f %.2f %.2f)", t.x, t.y, t.z); log(line); } for (int i = 0; i < 2; ++i) if (stereo::carrying(i)) { const cam::Vec3 r = stereo::carried().real_place(i); char line[160]; std::snprintf(line, sizeof(line), "  porte : plus dessine depuis %llu images, vu a (%.2f %.2f %.2f)", stereo::carried().unseen(i), r.x, r.y, r.z); log(line); } for (const solid::Thing& t : stereo::surroundings()) { const cam::Vec3 c = t.center(); char line[160]; std::snprintf(line, sizeof(line), "  autour : %u, %.2f m, centre (%.2f %.2f %.2f), %zu triangles%s", t.buffer, t.size(), c.x, c.y, c.z, t.mesh->size(), t.soft ? ", souple" : ""); log(line); } for (const auto& v : input.around) { const auto& p = v.place; char line[160]; const cam::Vec3 a{(v.part->a.x + v.part->b.x) / 2, (v.part->a.y + v.part->b.y) / 2, (v.part->a.z + v.part->b.z) / 2}; std::snprintf(line, sizeof(line), "  a portee : %s #%d a (%.2f %.2f %.2f)", v.model->name.c_str(), v.id, p.at(0, 0) * a.x + p.at(0, 1) * a.y + p.at(0, 2) * a.z + p.at(0, 3), p.at(1, 0) * a.x + p.at(1, 1) * a.y + p.at(1, 2) * a.z + p.at(1, 3), p.at(2, 0) * a.x + p.at(2, 1) * a.y + p.at(2, 2) * a.z + p.at(2, 3)); log(line); } }
    for (int i = 0; i < 2; ++i) if (aimed.pulse[i] > 0) { if (chosen.buzz) headset->vibrate(i, aimed.pulse[i] * chosen.buzz / 100); if (pilot) log(aimed.pulse[i] > 0.5f ? "geste : actionne" : "geste : contact"); }
    if (chosen.buzz && !menu_mode) for (int i = 0; i < 2; ++i) {
        static TouchFeel feel[2];
        const cam::Vec3 seen = hand::position(input.hands[i].grip), o = shown_offset[i];
        TouchFeel::Input in;
        in.visible = frame.hands[i].visible;
        in.blocked = bodies[i].blocked();
        in.holding = aimed.held[i];
        in.real = {seen.x - o.x, seen.y - o.y, seen.z - o.z};
        in.stopped = aimed.bodily[i] ? stopped[i] : 0;
        in.pressed = bodies[i].pushed();
        in.water = moves.water(i);
        in.now = standing.when;
        if (in.blocked) if (const solid::Touch t = solid::touch(things, seen, 0.12); t.on && t.thing) {
            in.surface = t.key | 1;
            in.on = hand::position(t.thing->back * cam::pose(0, 0, 0, 1, seen));
            in.normal = t.normal;
            in.matter = t.loose ? TouchFeel::OBJECT : t.size > 60 || (input.world && input.world->built(t.at)) ? TouchFeel::STONE : TouchFeel::METAL;
        }
        const TouchFeel::Output felt_now = feel[i].update(in);
        if (felt_now.force > 0 && aimed.pulse[i] <= 0) headset->vibrate(i, felt_now.force * chosen.buzz / 100, felt_now.hertz, felt_now.lasts);
        if (pilot && felt_now.force > 0) { char line[120]; std::snprintf(line, sizeof(line), "toucher : main %s, force %.2f, %.0f Hz, %.0f ms, matiere %d", i ? "droite" : "gauche", felt_now.force, felt_now.hertz, felt_now.lasts * 1000, int(in.matter)); log(line); }
    }
    move_body(standing, input, log);
    if (pilot) {  // ce que l'oeil voit bouger, image par image
        static FILE* sheet = nullptr;
        if (pilot->measure && !sheet) { if (!_wfopen_s(&sheet, (folder + L"mesure.csv").c_str(), L"w") && sheet) game_camera::record((folder + L"appels.bin").c_str()), std::fputs("ms;barre x;y;z;personnage x;y;z;vue x;y;z;a la barre;camera x;y;z;regard x;y;z;sol x;y;z;cap;etat;pied gauche x;z;pose;cap;pied droit x;z;pose;cap;buste\n", sheet); }
        else if (!pilot->measure && sheet) { std::fclose(sheet); sheet = nullptr; game_camera::record(nullptr); }
        if (sheet) {
            cam::Vec3 wheel;
            for (const auto& v : input.around) if (v.part->kind == parts::WHEEL) wheel = hand::position(v.place);
            const cam::Vec3 right = game_camera::to_rest({1, 0, 0}), ahead = game_camera::to_rest({0, 0, 1}), sole = moves.under();
            const avatar::Stand& feet = stereo::stand();  // dans le monde, pour voir s'ils glissent
            const auto world = [&](const cam::Vec3& p) { const cam::Vec3 w = game_camera::from_rest({p.x + standing.lead.x, 0, p.z + standing.lead.z}); return cam::Vec3{standing.at.x + w.x, 0, standing.at.z + w.z}; };
            const cam::Vec3 left = world(feet.foot[0].at), right_foot = world(feet.foot[1].at);
            const cam::Vec3 view{standing.at.x + cam::dot(right, standing.lead), standing.at.y + standing.lead.y, standing.at.z + cam::dot(ahead, standing.lead)};
            std::fprintf(sheet, "%.2f;%.4f;%.4f;%.4f;%.4f;%.4f;%.4f;%.4f;%.4f;%.4f;%d;%.5f;%.5f;%.5f;%.6f;%.6f;%.6f;%.4f;%.4f;%.4f;%.5f;%d;%.4f;%.4f;%d;%.3f;%.4f;%.4f;%d;%.3f;%.3f\n", 1000 * standing.when, wheel.x, wheel.y, wheel.z, standing.at.x, standing.at.y, standing.at.z, view.x, view.y, view.z, aimed.at_helm,
                         standing.raw.x, standing.raw.y, standing.raw.z, standing.way.x, standing.way.y, standing.way.z, sole.x, sole.y, sole.z, footing.heading(), 2 * int(aimed.on_ladder), left.x, left.z, feet.foot[0].down, feet.foot[0].turned, right_foot.x, right_foot.z, feet.foot[1].down, feet.foot[1].turned, pack.turned());
        }
    }
    if (pilot) if (const std::string keys = game_input::sent(); !keys.empty()) log(("touches :" + keys).c_str());
    game_camera::lean_with_seat(panel.settings.lean != 0);
    // La geometrie a deux images de retard : le bateau a avance d'autant.
    game_camera::set_anchor(aimed.anchored, aimed.anchor, {aimed.lead, aimed.lead_steady, {standing.at.x + 2 * drift.x, standing.at.y + 2 * drift.y, standing.at.z + 2 * drift.z}});
    if (moves.owns()) aimed.move_x = aimed.move_y = 0;  // tenu a une coque : les touches du jeu tireraient contre nous
    if (panel.spot.touched) commands[1].trigger = panel.spot.pressed ? 1.0f : 0.0f;  // toucher la carte du doigt, c'est cliquer
    if (tablet_gas != 0) aimed.throttle = tablet_gas;
    use_bench(window, commands, log);
    game_input::update(window, commands, menu_mode, pointer.shown && !panel.busy() && !numbers.busy(), pointer.x, pointer.y, aimed, log);
}

// Point blanc la ou vise la main, quand l'image est un simple ecran.
void draw_dot() {
    if (!pointer.shown) return;
    const double r = 0.008;
    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();
    glDisable(GL_DEPTH_TEST);
    glBegin(GL_TRIANGLE_FAN);
    glColor3f(1, 1, 1);
    for (int i = 0; i < 24; ++i) glVertex2d(pointer.x + r * std::cos(i * 0.2618), pointer.y + r * window_aspect * std::sin(i * 0.2618));
    glEnd();
}

void draw_hands(int eye) {
    hand_model::Ray ray;
    const Headset::Eye& seen = frame.eyes[eye];
    if (spyglass.looking()) { panel::eyepiece(seen.fov, spyglass.iris()); return; }
    if (panel.busy()) { if (panel.distance() > 0) ray = {panel.hand(), panel.distance(), false}; }
    else if (pointer.shown) ray = {1, pointer.distance, false};
    else if (aimed.active && !aimed.contact && panel.settings.ray && !(tools_out[aimed.hand] && item_hold(tools_out[aimed.hand]).weapon)) ray = {aimed.hand, aimed.distance / player_size(), aimed.distance < 0.12};
    if (!menu_mode) for (const auto& arm : aims) if (arm.id) {
        const cam::Vec3 look = hand::position(at_rest(seen.pose));
        const Sighting sights = Sighting::through(arm.place, item_hold(arm.id), look);
        for (int i = 0; i < sights.count; ++i) panel::glow(seen.fov, seen.pose, hand::position(in_headset(cam::pose(0, 0, 0, 1, sights.dots[i].at))), sights.dots[i].radius / player_size(), sights.dots[i].red, sights.dots[i].shown);
    }
    if (!menu_mode) for (const Ring& r : rings) panel::ring(seen.fov, seen.pose, r.place, r.radius, r.hot, r.shown);
    panel.draw(seen.fov, seen.pose);
    hand::Pair gloves = frame.hands;
    for (int i = 0; i < 2; ++i) if (stereo::shows_hand(i)) gloves[i].has_joints = false;  // celle du personnage y est deja
    hand_model::draw(gloves, seen.fov, seen.pose, ray, solids);
    panel.draw_hints(seen.fov, seen.pose);
    if (spyglass.masks()) panel::eyepiece(seen.fov, spyglass.iris());
}

// Panneau VR : ouverture, clics, et actions qui depassent les reglages.
void use_panel(HWND window, Log log) {
    static ULONGLONG photo_at = 0;
    const ULONGLONG now = GetTickCount64();
    if (pilot && pilot->panel != Pilot::NO_PANEL) { if (pilot->panel < 0) panel.close(); else panel.show(VrMenu::Page(pilot->panel)); pilot->panel = Pilot::NO_PANEL; }
    if (pilot && !pilot->setting.empty()) { panel.settings.read(pilot->setting); pilot->setting.clear(); }
    const bool was_open = panel.open();
    locate_tablet();
    PlayerPanel::Input in{frame, origin, (screen_mode || framed) && !game_screen, pointer.shown, pointer.x, pointer.y, window_aspect, !menu_mode && !screen_mode, (aimed.at_helm || remote >= 0) && !menu_mode, number_entry};
    in.bench = framed && benching, in.tablet = tablet.there, in.place = tablet.real, in.reading = tablet.read;
    in.game = game_screen, in.ours = game_input::ours() && !number_entry;
    in.now = now;
    const auto action = panel.update(in);
    static int was_shown = 0;  // ferme, sur la tablette, en grand
    if (const int shown = !game_screen ? 0 : panel.screen.held ? 1 : 2; shown != was_shown) { was_shown = shown; static const char* const names[] = {"ferme", "sur la tablette", "en grand"}; log((std::string("ecran du jeu : ") + names[shown]).c_str()); }
    if (action != VrMenu::NOTHING) log(("tablette : action " + std::to_string(int(action))).c_str());
    if (const PlayerPanel::Spot& s = panel.spot; s.on) pointer = {true, s.x, s.y, s.distance};
    // Carte et menu du jeu : fermer d'abord celui qui est ouvert.
    static VrMenu::Action next = VrMenu::NOTHING;
    static ULONGLONG next_until = 0;
    if (action == VrMenu::MAP || action == VrMenu::PAUSE) { next = action; next_until = now + 1500; if (menu_mode) game_input::ask_shut(); }
    if (action == VrMenu::SHUT) game_input::ask_shut();
    if (next != VrMenu::NOTHING && !menu_mode) { if (next == VrMenu::MAP) game_input::ask_map(); else game_input::ask_pause(); next = VrMenu::NOTHING; }
    if (now > next_until) next = VrMenu::NOTHING;
    if (const char c = panel.typed()) { game_input::type(window, c); if (pilot) log((std::string("clavier : ") + c).c_str()); }  // jamais dans le journal d'un joueur
    if (number_entry != numbers.active()) { if (number_entry) numbers.open(keypad_large); else numbers.close(); }
    static bool entered = false;
    const bool enter = (panel.pressed_key() == 0x1C || (pilot && std::exchange(pilot->enter, false))) && numbers.active();
    if (enter && !entered) numbers.enter();
    entered = enter;
    numbers.run(window);
    unsigned pressed = panel.pressed_key();  // touches 1 a 6 et gachette du poste : celles que le joueur a choisies
    if (pressed >= 0x02 && pressed <= 0x07) pressed = game_keys::scan(game_keys::Action(game_keys::HOTKEY_1 + int(pressed) - 0x02), pressed);
    if (pressed == 0x39) pressed = game_keys::scan(game_keys::TRIGGER, pressed);
    tablet_gas = pressed == VrMenu::GAS_UP ? 1.0f : pressed == VrMenu::GAS_DOWN ? -1.0f : 0.0f;
    if (tablet_gas != 0) pressed = 0;  // par le meme chemin que le stick : les touches choisies par le joueur
    game_input::hold_key(window, enter ? 0 : pressed);
    if (panel.open() != was_open) log(panel.open() ? "panneau VR ouvert" : ("panneau VR ferme, reglages : " + one_line(panel.settings.text())).c_str());
    int felt = 1;
    if (const float strength = panel.buzz(felt); strength > 0 && panel.settings.buzz) headset->vibrate(felt, strength * panel.settings.buzz / 100);
    if (was_open && !panel.open()) panel.reminder_until = now + 6000;
    headset->tracked_fingers = panel.settings.tracked != 0;
    if (action == VrMenu::RECENTER) { if (screen_mode || menu_mode) recenter(log); else recentre_on_body(off_centre().y, "tablette", log); }
    if (action == VrMenu::LEAVE_VR && !pilot) { wanted = lost = false; log("VR quittee depuis le menu ; Ctrl+Tab pour y revenir"); }
    if (action == VrMenu::PHOTO) photo_at = now + 3000;  // le temps de montrer le defaut
    if (photo_at && now > photo_at) {
        photo_at = 0;
        SYSTEMTIME t;
        GetLocalTime(&t);
        char name[40];
        std::snprintf(name, sizeof(name), "photo-%02u%02u%02u", t.wHour, t.wMinute, t.wSecond);
        headset->photo = folder + std::wstring(name, name + std::strlen(name));
        log((std::string("photo enregistree : ") + name).c_str());
        describe_controllers(log);
        for (int i = 0; i < 2; ++i) headset->vibrate(i, 1);
    }
}

// ======================== Images ========================
// La fenetre du jeu prend la taille de l'image d'un oeil. Trois essais : un jeu en plein ecran, ou Windows, peut refuser.
void fit_window(HWND window, Log log) {
    const ImageSize eye = headset->image(), size = menu_mode ? eye.screen() : eye;
    static ImageSize asked;
    static int tries = 0;
    static ULONGLONG again = 0;
    if (!size.width) return;
    if (asked.width != size.width || asked.height != size.height) asked = size, tries = 0, again = 0;
    RECT area{};
    GetClientRect(window, &area);
    if (area.right == size.width && area.bottom == size.height) { tries = 0; return; }  // casque retire puis remis : de nouveau trois essais
    if (tries >= 3 || GetTickCount64() < again) return;
    again = GetTickCount64() + 1500;
    const bool done = game_input::fit(window, size.width, size.height);
    if (++tries == 1 && !menu_mode) log(done ? ("image : " + std::to_string(size.width) + "x" + std::to_string(size.height) + " par oeil").c_str() : "image : le jeu est en plein ecran, il garde sa taille. En fenetre, elle serait plus nette");
}

void open_frame(HDC dc, Log log) {
    const HWND window = WindowFromDC(dc);
    if (pilot) pilot->run(window, log);
    const bool worn = headset->begin(dc, menu_mode, frame, log);
    if (worn) worn_at = GetTickCount64();
    frame_clock.lap(Stopwatch::WAIT);
    if (!worn) {
        if (GetTickCount64() - worn_at > 2000) game_input::unfit(window);  // casque pose : la fenetre reprend sa taille
        frame_clock.pause();
        if (!screen_mode || aimed.anchored) pause();  // casque pose : le jeu reprend l'ecran
        settled_at = GetTickCount64() + 1500;
        game_input::keep_awake(window, false);
        return;
    }
    static LastSeen last_seen[2];
    for (int i = 0; i < 2; ++i) {
        gestures::resize(frame.hands[i], panel.settings.hands / 100.0);
        last_seen[i].update(frame.hands[i], hand::position(frame.eyes[0].pose), GetTickCount64() / 1000.0);
    }
    retries = 0;
    if (pilot && !pilot->vr) { game_camera::disable(); return; }
    game_input::keep_awake(window, true);
    fit_window(window, log);

    // Recentrer : F9, menu VR, et casque remis. La hauteur prise pendant qu'on l'enfile serait fausse.
    if (!pilot) {
        const bool settled = settled_at && GetTickCount64() > settled_at;
        // Un bond de la tete qu'aucun joueur ne ferait : le casque a change d'espace sans le dire.
        static cam::Mat4 before;
        static ULONGLONG before_at = 0;
        const cam::Mat4& eye = frame.eyes[0].pose;
        const double leapt = cam::length(hand::minus(hand::position(eye), hand::position(before))), turned = std::remainder(std::atan2(eye.at(0, 2), eye.at(2, 2)) - std::atan2(before.at(0, 2), before.at(2, 2)), 6.283185307179586);
        const bool moved = GetTickCount64() - before_at < 60 && (leapt > 0.25 || (std::abs(turned) > 0.5 && std::abs(eye.at(1, 2)) < 0.7));
        before = eye, before_at = GetTickCount64();
        if (frame.recentred || moved) log(frame.recentred ? "recentre depuis le casque" : "le casque a change d'espace");
        if (!origin_known || settled || frame.recentred || moved || GetAsyncKeyState(VK_F9) & 1) recenter(log);
        if (settled) settled_at = 0;
    }
    menu_mode = game_input::menu_open(window, log);
    number_entry = menu_mode && (number_entry || GetTickCount64() < keypad_until);
    game_camera::describe(!screen_mode && !framed, log);
    game_body::tell(log);
    game_body::menu(menu_mode);
    if (!menu_mode) framed = false;
    game_screen = menu_mode && in_person();
    framed = menu_mode && !game_screen && !screen_mode;
    if (!menu_mode && !screen_mode) keep_centred(log);
    lengthen_arms();
    find_pointer();
    use_panel(window, log);
    if (!pilot || pilot->aim) command_game(window, log);
    else game_camera::set_anchor(false, 0);
    if (!pilot) {
        watch_pace(log);
        static int kind = -1;
        const int now = frame.hands[0].bare || frame.hands[1].bare ? 2 : frame.hands[0].visible || frame.hands[1].visible ? 1 : 0;
        if (kind != now) { kind = now; if (now == 1) describe_controllers(log); log(now == 2 ? "mains nues" : now ? "manettes" : "aucune main visible"); }
    }
    frame_open = true;
    if (!stereo_ready) return;

    RECT area{};
    GetClientRect(window, &area);
    const int width = area.right > 0 ? area.right : 1280, height = area.bottom > 0 ? area.bottom : 720;
    window_aspect = double(width) / height;
    stereo::View views[2];
    double widest = 1;
    for (int i = 0; i < 2; ++i) {
        views[i] = {spyglass.narrowed(frame.eyes[i].fov), at_rest(frame.eyes[i].pose)};
        for (double t : {-views[i].fov.left, views[i].fov.right, -views[i].fov.down, views[i].fov.up}) widest = t > widest ? t : widest;
    }
    stereo::show_interface({game_screen, !panel.screen.shown, at_rest(panel.screen.place), panel.screen.width / 2 * player_size()});
    stereo::begin(views, width, height, framed ? 0.022 : 0);  // un tiers de l'ecart des yeux : le relief se sent, et le point vise ne se dedouble pas
    if (!menu_mode) stereo::probe(aiming.samples());
    // Champ carre qui couvre les deux yeux, avec une marge : la tete aura encore bouge.
    if (framed) game_camera::leave_alone();
    else game_camera::set_head(views[0].pose, widest * 1.15, window_aspect, menu_mode, number_entry);
    frame_clock.lap(Stopwatch::MOD);
}

Headset::Board glass() { return {origin * cam::pose(0, 0, 0, 1, {0, 0, -Headset::SCREEN_DISTANCE}), window_aspect}; }

void close_frame(HDC dc, Log log) {
    frame_open = false;
    frame_clock.lap(Stopwatch::GAME);
    const bool scene = stereo_ready && stereo::has_scene();
    screen_mode = !scene;
    if (!scene && game_screen) {  // la carte : le jeu ne dessine plus le monde
        for (int eye = 0; eye < 2; ++eye) headset->take(dc, eye, Headset::SCENE, [&] {
            if (!eye) map_view.take();
            map_view.draw(frame.eyes[eye], eye, panel, tablet.there && panel.screen.held ? &tablet.real : nullptr);
            draw_hands(eye);
        });
        if (stereo_ready) stereo::end(log);
        headset->finish(dc, Headset::SCENE, {origin});
        frame_clock.lap(Stopwatch::SEND);
        return;
    }
    const auto on_glass = [] { panel.draw_on_screen(); draw_dot(); };
    if (framed && scene) {
        headset->take(dc, 0, Headset::WINDOW, on_glass);
        const bool both = stereo::replay_right();
        stereo::end(log);
        if (both) headset->take(dc, 1, Headset::WINDOW, on_glass);
        headset->finish(dc, both ? Headset::WINDOW : Headset::SCREEN, glass());
        frame_clock.lap(Stopwatch::SEND);
        return;
    }
    headset->take(dc, 0, scene ? Headset::SCENE : Headset::SCREEN, [&] { if (scene) { if (!menu_mode) map_view.remember(0, frame.eyes[0]); draw_hands(0); } else { panel.draw_on_screen(); draw_dot(); } });
    if (scene) stereo::read_depth();
    const bool both = scene && stereo::replay_right();
    if (stereo_ready) stereo::end(log);
    if (both) headset->take(dc, 1, Headset::SCENE, [] { if (!menu_mode) map_view.remember(1, frame.eyes[1]); draw_hands(1); });
    headset->finish(dc, both ? Headset::SCENE : Headset::SCREEN, glass());
    frame_clock.lap(Stopwatch::SEND);
    static ULONGLONG told = 0;
    if (GetTickCount64() - told > 5000) { told = GetTickCount64(); log(frame_clock.report().c_str()); }
}

// Les textes du mod : la langue choisie, ou celle de Windows.
void follow_language() {
    static const bool french = PRIMARYLANGID(GetUserDefaultUILanguage()) == LANG_FRENCH;
    words::speak_english(panel.settings.language == 1 || (panel.settings.language == 0 && !french));
}

template <class Work>
void guarded(HDC dc, Log log, Work work) {
    if (broken || !wglGetCurrentContext()) return;
    try {
        work();
    } catch (const std::exception& error) {
        log(error.what());
        log(broken ? "VR indisponible" : "VR eteinte, le jeu continue. Ctrl+Tab pour reessayer.");
        wanted = false;
        lost = true;
        try { if (headset) turn_off(dc); } catch (const std::exception&) {}
    }
}
}  // namespace

void vr_mode::simulate(const std::wstring& prefix) {
    pilot = std::make_unique<Pilot>(prefix.substr(0, prefix.find_last_of(L'\\') + 1) + L"pilote.txt");
    headset = make_simulated_headset(prefix, pilot->pose);
    game_input::isolate();
}

// Essais : la fenetre du jeu telle quelle, en image Windows.
static void save_screen(const std::wstring& file) {
    GLint bound = 0;
    glGetIntegerv(0x8CAA /* READ_FRAMEBUFFER_BINDING */, &bound);
    if (bound) return;  // pas encore la fenetre : a l'image suivante
    RECT area{};
    GetClientRect(WindowFromDC(wglGetCurrentDC()), &area);
    const int w = area.right / 4 * 4, h = area.bottom;
    std::vector<unsigned char> pixels(size_t(w) * h * 3);
    glReadBuffer(GL_BACK);
    glReadPixels(0, 0, w, h, 0x80E0 /* BGR */, GL_UNSIGNED_BYTE, pixels.data());
    BITMAPINFOHEADER info{sizeof(info), w, h, 1, 24, BI_RGB, DWORD(pixels.size()), 0, 0, 0, 0};
    BITMAPFILEHEADER head{0x4D42, DWORD(sizeof(head) + sizeof(info) + pixels.size()), 0, 0, DWORD(sizeof(head) + sizeof(info))};
    if (FILE* out = nullptr; !_wfopen_s(&out, file.c_str(), L"wb") && out) { std::fwrite(&head, 1, sizeof(head), out); std::fwrite(&info, 1, sizeof(info), out); std::fwrite(pixels.data(), 1, pixels.size(), out); std::fclose(out); }
    pilot->screen.clear();
}

// A l'ecran : dire pendant dix secondes comment passer en VR, puis se taire.
static void tell_switch(HDC dc) {
    static ULONGLONG until = 0;
    static bool was_on_screen = false;
    const bool on_screen = pilot ? !pilot->vr : headset && !headset->connected();
    if (on_screen != was_on_screen) { was_on_screen = on_screen; until = GetTickCount64() + 10000; }
    if (!on_screen || GetTickCount64() > until || broken) return;
    RECT area{};
    GetClientRect(WindowFromDC(dc), &area);
    const double wide = area.bottom > 0 ? double(area.right) / area.bottom : 1.78;
    headset->over_window(dc, [&] { panel::label(lost ? "StormworkVR : ouvrez SteamVR, la VR s'active seule" : "StormworkVR : Ctrl+Tab pour passer en VR", {-0.3 * wide, 0.3 * wide, -0.3, 0.3}, {}, {0, -0.21, -1.1}); });
}

void vr_mode::before_swap(HDC dc, Log log) {
    guarded(dc, log, [&] {
        tell_switch(dc);
        if (pilot && !pilot->screen.empty()) save_screen(folder + L"ecran-" + std::wstring(pilot->screen.begin(), pilot->screen.end()) + L".bmp");
        if (frame_open) close_frame(dc, log);
    });
}

void vr_mode::after_swap(HDC dc, Log log) {
    guarded(dc, log, [&] {
        if (!prepared) { prepared = true; prepare(dc, log); }
        follow_language();
        if (!pilot) {
            follow_switch(dc, log);
            if (!headset->connected()) return;
        }
        open_frame(dc, log);
    });
}
