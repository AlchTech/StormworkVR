#include "core/grasp.hpp"
#include <algorithm>
#include <cmath>

using cam::Vec3;
using hand::minus;
namespace {
constexpr unsigned long long BLIND = 300, BLIND_HIGH = 1200;  // ms sans voir la main ; sur une echelle, elle passe hors de vue
constexpr double MAGNET = 0.20, OUT = 0.06;    // metres : un petit objet vient a la main ; a partir de ce point devant la paume
constexpr double ANY = 0.07;                  // metres : tirer une barre fixe
constexpr unsigned long long LATE = 400, LATE_HIGH = 900;  // ms : fermer la main juste avant de toucher compte encore ; en grimpant, plus tot
constexpr double REACH = 0.075;               // metres entre la main et une poignee
constexpr double FULL = 0.80, OPENS = 0.45;   // radians : butee d'une poignee, et angle qui actionne
constexpr double STILL = 0.12, TILT = 0.28, ASTRAY = 0.45;    // manche : part de sa course sans effet ; radians, penche a fond ; metres
constexpr double KEY_OPENS = 0.6;             // radians : 35 degres de poignet
constexpr unsigned long long STARTS = 1800;   // ms : le jeu veut la touche tenue une seconde, une fois la cle visee
constexpr double PRESSED = 0.005, TIP = 0.008;  // metres : bouton enfonce ; epaisseur du doigt
constexpr unsigned long long TAP = 250;       // ms : un appui bref laisse au jeu le temps de viser

Vec3 apply(const cam::Mat4& m, Vec3 p) {
    return {m.at(0, 0) * p.x + m.at(0, 1) * p.y + m.at(0, 2) * p.z + m.at(0, 3), m.at(1, 0) * p.x + m.at(1, 1) * p.y + m.at(1, 2) * p.z + m.at(1, 3),
            m.at(2, 0) * p.x + m.at(2, 1) * p.y + m.at(2, 2) * p.z + m.at(2, 3)};
}
Vec3 closest(Vec3 a, Vec3 b, Vec3 p) {
    const Vec3 way = minus(b, a);
    const double size = cam::dot(way, way), t = size > 1e-9 ? (std::max)(0.0, (std::min)(1.0, cam::dot(minus(p, a), way) / size)) : 0;
    return {a.x + way.x * t, a.y + way.y * t, a.z + way.z * t};
}
Vec3 tip_of(const hand::Hand& hand) { return hand::position(hand.has_joints ? hand.joints[hand::INDEX_TIP] : hand.aim); }
// Index tendu, les autres doigts replies.
bool pointing(const hand::Hand& hand) {
    if (!hand.has_joints) return hand.squeeze > 0.6f && hand.trigger < 0.3f;
    const Vec3 wrist = hand::position(hand.joints[hand::WRIST]);
    const double index = cam::length(minus(hand::position(hand.joints[hand::INDEX_TIP]), wrist)), middle = cam::length(minus(hand::position(hand.joints[hand::MIDDLE_TIP]), wrist));
    return index > 0.13 && middle < index - 0.04;
}
// Le viseur du jeu ne voit pas les boutons, les cles ni les manches : seulement les blocs de 25 cm qui les portent, derriere le
// panneau. Le milieu d'un bloc est l'origine de son modele, et la piece en depasse vers y (une barre, une roue : vers z).
constexpr double HALF = 0.125, INSIDE = 0.06;
places::Switch block(const cam::Mat4& frame, Vec3 centre) {
    places::Switch b;
    b.place = frame * cam::pose(0, 0, 0, 1, centre);
    b.back = cam::rigid_inverse(b.place);
    b.half = {HALF, HALF, HALF};
    return b;
}
// Un point de ce bloc, au plus pres de wanted, que le regard rencontre avant les blocs voisins. Avec le plus de marge possible :
// le bateau bouge, et le regard avec.
Vec3 clear_aim(const places::Switch& own, const std::vector<places::Switch>& others, Vec3 eyes, Vec3 wanted) {
    const auto good = [&](Vec3 p, double margin) {
        places::Switch in = own;
        in.half = {HALF - margin, HALF - margin, HALF - margin};
        const double mine = in.meets(eyes, p);
        return mine <= 1 && std::none_of(others.begin(), others.end(), [&](places::Switch o) { o.half = {HALF + margin, HALF + margin, HALF + margin}; return o.meets(eyes, p) <= mine; });
    };
    constexpr double MARGINS[] = {0.045, 0.030, 0.015, 0};
    constexpr int N = 3;
    for (double margin : MARGINS) {
        if (good(wanted, margin)) return wanted;
        Vec3 best;
        double nearest = 1e9;
        for (int x = -N; x <= N; ++x) for (int y = -N; y <= N; ++y) for (int z = -N; z <= N; ++z) {
            const double k = (HALF - margin) * 0.98 / N;
            const Vec3 p = apply(own.place, {x * k, y * k, z * k});
            const double d = cam::length(minus(p, wanted));
            if (d < nearest && good(p, margin)) { nearest = d; best = p; }
        }
        if (nearest < 1e9) return best;
    }
    return wanted;
}
bool on_grid(const parts::Visible& p) { return p.model->name.rfind("component_", 0) == 0 && p.model->name.rfind("component_door", 0) && p.part->kind < parts::CRANK && p.part->kind != parts::SLIDER; }
Vec3 aim_at(const parts::Visible& v, Vec3 local, const std::vector<parts::Visible>& around, Vec3 eyes) {
    if (v.part->kind >= parts::CRANK) {
        const Vec3 seat = apply(v.place, v.part->look), held = apply(v.place, v.part->nearest(local));
        // Debout sur le siege, il est droit sous les yeux : le regard n'y a plus de cap et tourne sur lui-meme. Ce que la main tient fait
        // partie du meme siege, et il est devant ; sauf un volant, que le regard traverse : alors ce qui est solide.
        const auto flat = [&](Vec3 p) { const Vec3 d = minus(p, eyes); return std::hypot(d.x, d.z) / (std::max)(1e-6, cam::length(d)); };
        Vec3 other = v.part->firm.empty() ? held : seat;
        for (const Vec3& p : v.part->firm) if (const Vec3 at = apply(v.place, p); flat(at) > flat(other)) other = at;
        return v.part->roams && flat(seat) < 0.42 && flat(other) > flat(seat) ? other : seat;  // plus de 65 degres vers le bas
    }
    if (v.part->kind == parts::PANEL) return apply(v.place, local);
    if (v.model->name.rfind("component_", 0)) return apply(v.place, local);
    if (v.part->kind == parts::KNOB) local.z = 0.03;  // l'epaisseur de la porte
    else local.y = (std::max)(-INSIDE, (std::min)(INSIDE, local.y));
    const Vec3 wanted = apply(v.place, local);
    if (!on_grid(v)) return wanted;
    std::vector<places::Switch> others;
    for (const parts::Visible& p : around) if (on_grid(p) && cam::length(minus(hand::position(p.place), hand::position(v.place))) > HALF) {
        others.push_back(block(p.place, {}));
        if (p.model->name == parts::LARGE_RACK) for (const double end : {-2 * HALF, 2 * HALF}) others.push_back(block(p.place, {0, 0, end}));  // il tient trois cases
    }
    return clear_aim(block(v.place, {}), others, eyes, wanted);
}
bool handle(const parts::Visible& v) { return v.part->kind != parts::BUTTON && v.part->kind != parts::RACK; }
}  // namespace

Vec3 Grasp::into_rack(const parts::Visible& rack, const std::vector<parts::Visible>& around, Vec3 eyes) { return aim_at(rack, {rack.part->a.x, HALF, rack.part->a.z}, around, eyes); }

void Grasp::feel(const hand::Hand& hand, const std::vector<solid::Thing>& things, double pushed) {
    things_ = &things;
    pushed_ = pushed;
    take_fit();
    if (held_ && fixed_) {  // suivre la prise : le bateau bouge, ou c'est nous
        double nearest = 0.5;
        for (const solid::Thing& t : things) {
            const Vec3 at = apply(t.place, anchor_local_);
            const double d = cam::length(minus(at, anchor_));
            if (t.key == taken_.key && d < nearest) { nearest = d; anchor_ = at; hung_ = t.place; }
        }
    }
    touch_ = {};
    tip_on_surface_ = on_switch_ = false;
    near_switch_ = -1;
    if (!hand.visible) return;
    // Creux de la main, base des doigts, puis bout du majeur : la main tendue attrape aussi.
    std::vector<std::pair<Vec3, double>> places{{hand::position(hand.grip), 0.11}};
    if (hand.has_joints) { places.push_back({hand::position(hand.joints[hand::MIDDLE_PROXIMAL]), 0.055}); places.push_back({hand::position(hand.joints[hand::MIDDLE_TIP]), 0.035}); }
    for (const auto& [place, reach] : places) {
        solid::Touch t = solid::touch(things, place, reach);
        if (t.soft) continue;  // cle, manche ou bouton : reconnus a part, avec leur geste
        t.loose = t.loose && std::find(refused_.begin(), refused_.end(), t.key) == refused_.end();
        if (t.on && (!touch_.on || (t.loose && !touch_.loose) || (t.loose == touch_.loose && t.distance < touch_.distance))) touch_ = t;
    }
    // Pas de petit objet : une barre a portee, sinon une surface vraiment touchee (etabli, ecran, mur).
    if (!touch_.on || !touch_.loose) {
        // Main tendue droit vers un barreau : les doigts butent dessus et la paume reste a 10 cm, alors que la vraie main y est deja.
        const double short_of = (std::min)(0.10, pushed_);
        const solid::Touch bar = enfold::nearest_bar(things, hand::position(hand.grip), high_ ? 0.19 : 0.13 + short_of, refused_);
        if (bar.on) touch_ = bar;
        else if (touch_.distance > (wet_ ? 0.10 : 0.045)) touch_ = {};
        // Echelle connue, ou deja dessus : barreau ou montant, elle se prend sans viser juste.
        const Vec3 palm = hand::position(hand.grip);
        const bool ladder = high_ || (world_ && std::any_of(world_->near_ladders().begin(), world_->near_ladders().end(), [&](const places::Ladder& l) { return l.has(palm); }));
        if (!touch_.on && ladder) if (const solid::Touch t = solid::touch(things, palm, high_ ? 0.22 : 0.17); !t.soft && !t.loose) touch_ = t;
    }
    // Rien sous la main : un petit objet un peu plus loin vient a elle, comme dans Half-Life: Alyx.
    if (!touch_.on && !held_) {
        std::vector<solid::Thing> small;
        for (const solid::Thing& t : things) if (t.loose() && !t.soft && std::find(refused_.begin(), refused_.end(), t.key) == refused_.end()) small.push_back(t);
        if (!small.empty()) {
            const Vec3 palm = hand::position(hand.grip), fingers = hand.has_joints ? minus(hand::position(hand.joints[hand::MIDDLE_PROXIMAL]), palm) : Vec3{-hand.grip.at(0, 2), -hand.grip.at(1, 2), -hand.grip.at(2, 2)};
            const double length = (std::max)(1e-6, cam::length(fingers));
            touch_ = solid::touch(small, {palm.x + fingers.x / length * OUT, palm.y + fingers.y / length * OUT, palm.z + fingers.z / length * OUT}, MAGNET);
        }
    }
    const Vec3 tip = tip_of(hand);
    const solid::Touch t = solid::touch(things, tip, 0.014);
    tip_on_surface_ = t.on;
    tip_point_ = t.on ? t.point : tip;
    if (world_) {
        // La boite d'un interrupteur deborde de son mur : il faut toucher le mur, dans la boite.
        const Vec3 palm = hand::position(hand.grip), middle = hand.has_joints ? hand::position(hand.joints[hand::MIDDLE_TIP]) : tip;
        const auto& all = world_->near_switches();
        for (int i = 0; i < int(all.size()) && !on_switch_; ++i) {
            if (near_switch_ < 0 && all[size_t(i)].has(tip, 0.10)) near_switch_ = i;
            if (all[size_t(i)].kind) continue;  // etabli, achat, penderie : ils ouvrent une fenetre, jamais par megarde
            for (const auto& [place, reach] : {std::pair{tip, 0.014}, std::pair{middle, 0.018}, std::pair{palm, 0.05}}) {
                if (!all[size_t(i)].has(place, 0.06)) continue;
                const solid::Touch on = solid::touch(things, place, reach);
                if (!on.on || on.loose || !all[size_t(i)].has(on.point, 0.02)) continue;
                on_switch_ = true;
                near_switch_ = i;
                switch_point_ = on.point;
                break;
            }
        }
    }
    // Comme dans KerbalVR : enfoncer de 4 mm declenche, quelle que soit la forme de la main.
    tip_on_control_ = t.on && t.control && t.distance < 0.0115 && pushed > (tip_on_control_ ? 0.001 : 0.004);
}

void Grasp::note_wheel(const parts::Visible& v, Vec3 at) {
    const Vec3 p = apply(v.back, at), c = apply(v.place, v.part->pivot);
    const Vec3 x = minus(apply(v.place, {1, 0, 0}), apply(v.place, {})), y = minus(apply(v.place, {0, 1, 0}), apply(v.place, {})), n = minus(apply(v.place, v.part->normal), apply(v.place, {}));
    // Vu du pilote, tourner a droite va dans le sens des aiguilles d'une montre.
    target_ = aim_at(v, p, {}, eyes_);  // le jeu donne le poste a qui regarde le moyeu
    wheel_ = {true, v.id, std::atan2(p.y - v.part->pivot.y, p.x - v.part->pivot.x), cam::dot(cam::cross(x, y), n) > 0 ? -1.0 : 1.0, c};
}

// Le manche suit la main autour de son pied. Le vehicule bouge : tout se compte par rapport au siege.
void Grasp::push_stick(const parts::Visible& v, Vec3 at) {
    const parts::Part& part = *v.part;
    const Vec3 local = apply(v.back, at), zero = apply(v.place, {});
    if (!seated_) start_ = local;  // le jeu deplace encore le corps vers le siege
    const Vec3 ahead = minus(apply(v.place, {0, 0, 1}), zero), up = minus(apply(v.place, {0, 1, 0}), zero), right = cam::cross(ahead, up), x = minus(apply(v.place, {1, 0, 0}), zero);
    const Vec3 gone = minus(apply(v.place, local), apply(v.place, start_));
    if (cam::length(gone) > ASTRAY) { held_ = wrapped_ = false; part_ = 0; closed_at_ = 0; pulse_ = 0.5f; stick_ = {}; return; }  // la main est partie loin
    const double arm = cam::length(minus({(part.a.x + part.b.x) / 2, (part.a.y + part.b.y) / 2, (part.a.z + part.b.z) / 2}, part.pivot)), full = (std::max)(0.04, (std::min)(0.09, 0.3 * arm));
    double side = cam::dot(gone, right) / full, forth = cam::dot(gone, ahead) / full;
    if (const double much = std::hypot(side, forth); much > 1) { side /= much; forth /= much; }
    const auto eased = [](double k) { const double free = (std::max)(0.0, std::abs(k) - STILL) / (1 - STILL); return std::copysign(free, k); };
    stick_ = {true, v.id, part.second, eased(side), eased(forth)};
    motion_ = {v.id, forth * TILT, side * TILT * (cam::dot(x, right) > 0 ? 1 : -1)};
    target_ = aim_at(v, local, {}, eyes_);
}

// Poignee, cle, manche : la main reste dessus et la suit, sans jamais l'arracher de son support.
void Grasp::wrap_part(const parts::Visible& v, const hand::Hand& hand) {
    const Vec3 palm = hand::position(hand.grip), local = v.part->nearest(apply(v.back, palm)), at = apply(v.place, local);
    // Direction de la barre a cet endroit : celle de la poignee, ou la tangente de la jante.
    const auto [a, b] = v.part->bar(local);
    Vec3 along = minus(b, a);
    if (v.part->rim()) along = {-(local.y - v.part->pivot.y), local.x - v.part->pivot.x, 0};
    along = minus(apply(v.place, along), apply(v.place, {}));
    const double size = cam::length(along);
    cam::Mat4 grip = hand.grip;
    if (size > 0.03) {
        enfold::Bar bar;
        bar.found = true;
        bar.center = at;
        bar.axis = cam::scale(along, 1 / size);
        grip = enfold::onto(bar, hand.grip);
    }
    grip.at(0, 3) = at.x; grip.at(1, 3) = at.y; grip.at(2, 3) = at.z;
    hung_ = v.part->kind == parts::WHEEL ? v.place * parts::motion(*v.part, wheel_angle_) : v.place;
    wrap_ = cam::rigid_inverse(hung_) * grip;
    bends_ = {};
    bends_.all(0.72f);
    bends_.curls.at[0][0] = 0;
    settle_ = {};
    fitting_ = nullptr;
    mesh_ = nullptr;
    wrapped_ = true;
}

// Une fois, a la prise : ou va la paume, et jusqu'ou se replient les doigts.
void Grasp::wrap_around(const hand::Hand& hand, const std::vector<solid::Thing>& things) {
    wrapped_ = false;
    settle_ = {};
    fitting_ = nullptr;
    mesh_ = nullptr;
    const solid::Thing* thing = nullptr;
    double nearest = 0.05;
    for (const solid::Thing& t : things) {
        const double d = cam::length(minus(apply(t.place, taken_.local), taken_.point));
        if (t.key == taken_.key && d < nearest) { nearest = d; thing = &t; }
    }
    if (!thing) return;
    std::vector<solid::Triangle> close = enfold::around(*thing, taken_.point, 0.14);
    const Vec3 palm = hand::position(hand.grip);
    const enfold::Bar bar = enfold::bar_at(close, taken_.point, palm);
    cam::Mat4 grip = hand.grip;
    if (!fixed_ || !bar.found) {  // livre, lampe, bord d'une table : chercher comment une main le tient
        std::vector<solid::Triangle> surface;
        for (const solid::Thing& t : things) {
            const bool same = std::abs(t.at[0] - thing->at[0]) + std::abs(t.at[1] - thing->at[1]) + std::abs(t.at[2] - thing->at[2]) < 0.01;
            if (fixed_ ? t.soft || t.loose() : !same) continue;
            const auto more = enfold::around(t, taken_.point, enfold::FIT_AROUND, 2000);
            surface.insert(surface.end(), more.begin(), more.end());
        }
        fitting_ = std::make_shared<Fitting>();
        fitting_->real = hand.grip;
        fitting_->back = thing->back;
        fitting_->fixed = fixed_;
        std::thread([job = fitting_, surface = std::move(surface), point = taken_.point, left = left_] {
            job->found = enfold::fit(surface, point, job->real, left);
            job->ready = true;
        }).detach();
    }
    if (fixed_) {
        if (!bar.found) return;  // a plat sur un mur : la main reste comme elle est, sauf si la recherche trouve un bord
        grip = enfold::onto(bar, hand.grip);
        hung_ = thing->place;
        wrap_ = thing->back * grip;
    } else {
        // Petit objet : une barre vient au creux du poing. Un objet plus gros se cale contre la paume si elle lui fait
        // face, sinon au bord de la main, sans y entrer.
        const Vec3 to = bar.found ? bar.center : taken_.point;
        const Vec3 way = minus(palm, to);
        const Vec3 back = cam::scale({hand.grip.at(0, 0), hand.grip.at(1, 0), hand.grip.at(2, 0)}, left_ ? -1 : 1);  // dos de la main
        const double size = cam::length(way), facing = size > 1e-6 ? (std::max)(0.0, cam::dot(way, back) / size) : 1;
        const double keep = bar.found ? 0 : 0.055 - 0.065 * facing;
        const Vec3 come = size > 1e-6 ? cam::scale(way, (size - keep) / size) : Vec3{};
        settle_ = cam::rigid_inverse(hand.grip) * cam::pose(0, 0, 0, 1, come) * hand.grip;
        cam::Mat4 drawn = thing->place;
        drawn.at(0, 3) += come.x; drawn.at(1, 3) += come.y; drawn.at(2, 3) += come.z;
        in_hand_ = cam::rigid_inverse(hand.grip) * drawn;
        mesh_ = thing->mesh;
        for (solid::Triangle& t : close) for (Vec3* p : {&t.a, &t.b, &t.c}) *p = {p->x + come.x, p->y + come.y, p->z + come.z};
    }
    bends_ = enfold::close_on(close, grip, left_);
    wrapped_ = true;
}

void Grasp::take_fit() {
    if (!fitting_ || !fitting_->ready) return;
    const auto job = std::move(fitting_);
    fitting_ = nullptr;
    const enfold::Fitted& fit = job->found;
    if (!held_ || part_ || job->fixed != fixed_ || !fit.found || (fixed_ && !fit.clasped)) return;
    bends_ = fit.bends;
    if (fixed_) wrap_ = job->back * fit.grip;  // hung_ suit deja l'objet
    else {
        // Garder la vraie main, amener l'objet : il se place dans la paume comme elle l'aurait pris.
        const cam::Mat4 before = settle_;
        settle_ = cam::rigid_inverse(fit.grip) * job->real;
        in_hand_ = settle_ * cam::rigid_inverse(before) * in_hand_;
    }
    wrapped_ = true;
}

// Le jeu deplace ce levier tant qu'on actionne l'une de ses moities : choisir la moitie vers la main.
// La manette pivote de 34 degres de part et d'autre du milieu de sa plaque ; ses deux moities, elles, ne bougent pas : deux blocs
// de 25 cm, avant et apres le pivot. Leurs axes sont ceux du vehicule, qu'une piece fixe voisine donne. way : 1 ou -1.
static Vec3 throttle_half(const parts::Visible& v, const std::vector<parts::Visible>& around, Vec3 eyes, int way) {
    const auto axis = [](const cam::Mat4& m, int c) { return Vec3{m.at(0, c), m.at(1, c), m.at(2, c)}; };
    Vec3 along = axis(v.place, 0), out = axis(v.place, 1);
    for (const parts::Visible& p : around) {
        if (p.part->kind == parts::SLIDER || p.part->kind == parts::KEY || p.model->name.rfind("component_", 0) || p.model->name.rfind("component_door", 0) == 0) continue;
        const Vec3 leaning[2] = {along, out};
        Vec3 found[2];
        for (int k = 0; k < 2; ++k) for (int c = 0; c < 3; ++c) {
            const Vec3 a = axis(p.place, c);
            const double d = cam::dot(a, leaning[k]);
            if (std::abs(d) > 0.75) found[k] = cam::scale(a, d < 0 ? -1 : 1);
        }
        if (cam::length(found[0]) < 0.5 || cam::length(found[1]) < 0.5) continue;  // un autre vehicule
        along = found[0];
        out = found[1];
        break;
    }
    const Vec3 pivot = hand::position(v.place), side = cam::cross(along, out);
    cam::Mat4 frame;
    const Vec3 columns[4] = {along, out, side, pivot};
    for (int c = 0; c < 4; ++c) { frame.at(0, c) = columns[c].x; frame.at(1, c) = columns[c].y; frame.at(2, c) = columns[c].z; }
    std::vector<places::Switch> others{block(frame, {-HALF * way, 0, 0})};
    for (const parts::Visible& p : around) if (on_grid(p)) others.push_back(block(p.place, {}));
    return clear_aim(block(frame, {HALF * way, 0, 0}), others, eyes, apply(frame, {HALF * way, INSIDE, 0}));
}

void Grasp::push_slider(const parts::Visible& v, Vec3 at, unsigned long long now, const std::vector<parts::Visible>& around) {
    const Vec3 lever = apply(v.back, at), first = start_;  // start_ : ou la main tenait le levier, dans son repere
    const double gap = lever.x - first.x;                  // la main est en avance de tant
    const int wanted = gap > (direction_ > 0 ? 0.006 : 0.015) ? 1 : gap < (direction_ < 0 ? -0.006 : -0.015) ? -1 : 0;
    // Le jeu garde la moitie ou l'appui a commence : lacher la touche avant d'appuyer sur l'autre.
    if (wanted != direction_) { direction_ = wanted; acted_at_ = 0; stalled_since_ = 0; turned_at_ = now; }
    // Le montrer dans la main sans attendre le jeu ; en butee, il n'avance plus : s'arreter avec lui.
    // L'ecart change : la main ou le levier bouge encore.
    if (!stalled_since_ || std::abs(gap - best_gap_) > 0.003) { stalled_since_ = now; best_gap_ = gap; }
    const double most = direction_ && now - stalled_since_ > 1500 ? 0.01 : 0.03;  // jamais hors de sa rainure : c'est la main qui reste sur lui
    motion_ = {v.id, (std::max)(-most, (std::min)(most, gap))};
    target_ = throttle_half(v, around, eyes_, direction_ ? direction_ : 1);
    if (direction_ && !acted_at_ && now - turned_at_ > 70) { acted_at_ = now; pulse_ = 0.3f; }
}

// La poignee suit la main ; en fin de course, elle actionne la porte.
void Grasp::hold_part(const parts::Visible& v, const hand::Hand& hand, unsigned long long now, const std::vector<parts::Visible>& around) {
    const parts::Part& part = *v.part;
    const Vec3 at = hand::position(hand.grip), pulled = minus(at, start_);
    double value = 0;
    roams_ = seated_ && part.roams;
    if (part.roams) {  // prise debout, de cote : une fois assis, la main se repose dessus comme elle est maintenant
        if (seated_ && arrives_) wrap_part(v, hand);
        arrives_ = !seated_;
    }
    if (part.kind == parts::STICK) { push_stick(v, at); return; }
    if (part.kind == parts::WHEEL) {
        note_wheel(v, at);
        hung_ = v.place * parts::motion(part, wheel_angle_);
        return;
    }
    if (part.kind == parts::CRANK) {  // le jeu tourne tant que la touche est tenue : la tenir tant que la main tourne
        const Vec3 gone = minus(at, turned_from_);
        if (cam::length(gone) > 0.03) { turned_from_ = at; if (now - closed_at_ > 120) turning_until_ = now + 350; }
        target_ = aim_at(v, {}, around, eyes_);
        if (now < turning_until_) { if (!acted_at_) act(now); else if (now / 160 % 2) pulse_ = 0.08f; }
        else acted_at_ = 0;
        return;
    }
    if (part.kind == parts::PANEL) {  // vers un bord ou vers l'autre, peu importe : elle s'ouvre ou se ferme
        const Vec3 along = minus(apply(v.place, {0, 0, 1}), apply(v.place, {}));
        if (std::abs(cam::dot(pulled, along)) > ANY) act(now);
        return;
    }
    if (part.kind == parts::KEY) {
        // Tourner le poignet autour de l'axe de la cle, jusqu'a un quart de tour.
        const cam::Mat4 turn = v.back * hand.grip * cam::rigid_inverse(start_grip_) * v.place;
        value = (std::max)(-1.57, (std::min)(1.57, std::atan2(turn.at(0, 2) - turn.at(2, 0), turn.at(0, 0) + turn.at(2, 2))));
        motion_ = {v.id, value};
        target_ = aim_at(v, part.pivot, around, eyes_);  // le jeu veut la touche tenue une seconde ou plus sur la cle ; le bateau bouge
        // Un tour de cle suffit, comme en vrai : la suite se fait seule. Un second tour demande de la ramener d'abord.
        if (std::abs(value) > KEY_OPENS && !key_turned_) { key_turned_ = true; starting_ = v.id; started_at_ = now; act(now); }
        else if (std::abs(value) < KEY_OPENS / 2) key_turned_ = false;
        return;
    }
    if (part.kind == parts::LEVER) {
        const double size = (std::max)(0.05, cam::length(minus(part.b, part.a)));
        value = std::asin((std::max)(0.0, (std::min)(1.0, -pulled.y / size)));
    } else if (part.kind == parts::KNOB) {
        // Rotation du poignet autour de l'axe du bouton, dans le repere de la porte.
        const cam::Mat4 turn = v.back * hand.grip * cam::rigid_inverse(start_grip_) * v.place;
        value = std::atan2(turn.at(1, 0) - turn.at(0, 1), turn.at(0, 0) + turn.at(1, 1));
        if (std::abs(value) < 0.05 && -pulled.y > 0.01) value = -pulled.y / (std::max)(0.04, part.half_x);
        if (part.rim()) {  // roue d'une porte de bateau : la main tourne avec elle
            const Vec3 from = apply(v.back, start_), to = apply(v.back, at);
            value = std::remainder(std::atan2(to.y - part.pivot.y, to.x - part.pivot.x) - std::atan2(from.y - part.pivot.y, from.x - part.pivot.x), 6.283185307179586);
        }
    } else if (part.kind == parts::ITEM) return;
    else if (cam::length(pulled) > ANY) act(now);
    value = (std::max)(-FULL, (std::min)(FULL, value));
    motion_ = {v.id, value};
    if (std::abs(value) > OPENS) act(now);
}

// Ou poser ce que la main lache : la premiere surface sous elle, sinon le sol.
Vec3 Grasp::beneath(Vec3 palm) const {
    constexpr double FLOOR = -1.6, STEP = 0.05;
    std::vector<solid::Thing> firm;
    if (things_) for (const solid::Thing& t : *things_) if (!t.loose() && !t.soft) firm.push_back(t);
    for (double y = palm.y - 0.04; y > FLOOR; y -= STEP) if (solid::touch(firm, {palm.x, y, palm.z}, STEP).on) return {palm.x, y, palm.z};
    return {palm.x, FLOOR, palm.z};
}

void Grasp::update(const hand::Hand& hand, const std::vector<parts::Visible>& around, bool allowed, unsigned long long now, bool carrying, bool missed, const Vec3* carried_at) {
    const double dt = last_ && now - last_ < 100 ? double(now - last_) / 1000 : 0.011;
    last_ = now;
    pulse_ = 0;
    took_item_ = false;
    wheel_was_ = wheel_.on || stick_.on;
    const Stick before = stick_;
    wheel_.on = roams_ = false;
    stick_ = {};
    // Le casque perd souvent une main de vue un court instant : elle ne lache pas pour autant.
    if (hand.visible) seen_at_ = now;
    else if (held_ && allowed && now - seen_at_ < (fixed_ && rungs_ ? BLIND_HIGH : BLIND)) { if (before.on) stick_ = before; else wheel_.on = wheel_was_; return; }
    const bool usable = allowed && hand.visible;
    const bool closed = usable && hand.squeeze > (closed_ ? 0.35f : 0.6f);
    if (closed && !closed_) closed_at_ = now;
    closed_ = closed;
    const auto find = [&](int id) -> const parts::Visible* {
        for (const auto& v : around) if (v.id == id) return &v;
        return nullptr;
    };
    // Le jeu assoit le personnage d'un bond : vu d'ici, son poste a saute de place et a change de numero. C'est celui dont nos yeux ont la place.
    if (held_ && part_ && kept_ && kept_->kind >= parts::WHEEL && !find(part_)) {
        double nearest = 0.6;
        for (const auto& v : around) if (v.part == kept_) if (const double off = cam::length(minus(apply(v.back, eyes_), v.part->eyes)); off < nearest) { nearest = off; part_ = v.id; }
    }
    // Une piece lachee revient en place en un dixieme de seconde.
    const auto spring = [&] { motion_.value *= std::exp(-dt / 0.05); motion_.side *= std::exp(-dt / 0.05); if (std::abs(motion_.value) + std::abs(motion_.side) < 0.0005) motion_ = {}; };

    if (starting_) {
        const parts::Visible* key = allowed ? find(starting_) : nullptr;
        if (!key || now - started_at_ > STARTS) { starting_ = 0; acted_at_ = 0; }
        else {
            if (now / 120 % 2) pulse_ = 0.12f;
            if (!held_ || !closed) {  // deja lachee : elle reste tournee jusqu'au bout
                held_ = wrapped_ = key_turned_ = false;
                part_ = 0;
                touching_ = true;
                target_ = aim_at(*key, key->part->pivot, around, eyes_);
                return;
            }
        }
    }
    // Le jeu tient l'objet a 2 m devant le personnage, jamais dans la main. Le lacher la-bas le ferait tomber au loin : regarder
    // d'abord ce qui est sous la main, il vient s'y appuyer, puis le lacher. Meme si la main s'est ouverte avant qu'on l'ait vu bouger.
    if (!held_ && !placing_since_ && !dropping_until_ && carrying && !bodily_) { placing_since_ = now; target_ = beneath(hand.visible ? hand::position(hand.grip) : target_); }
    if (placing_since_ && allowed) {
        const unsigned long long spent = now - placing_since_;
        const Vec3 gap = carried_at ? minus(*carried_at, target_) : Vec3{9, 0, 0};
        touching_ = true;
        acted_at_ = 0;
        if (spent < 700 && !(spent > 150 && cam::length(gap) < 0.35)) return;
        placing_since_ = 0;
        dropping_until_ = now + 150;
        acted_at_ = now;
        pulse_ = 0.3f;
        return;
    }
    if (!usable) { touching_ = held_ = pressing_ = brief_ = fixed_ = false; acted_at_ = 0; part_ = 0; spring(); return; }
    const Vec3 at = hand::position(hand.grip), tip = tip_of(hand);

    // --- Objet tenu ---
    if (held_ && !closed) {
        // Objet porte : un second appui le repose.
        if ((carrying_ || carrying) && !bodily_) { placing_since_ = now; target_ = beneath(at); }
        acted_at_ = 0;
        // Decor serre un instant sans tirer : l'actionner (etabli, ecran). Tenu ou tire : on s'y accrochait.
        if (fixed_ && now - closed_at_ < 500 && cam::length(pull_) < 0.04) { target_ = anchor_; dropping_until_ = now + 200; acted_at_ = now; pulse_ = 0.6f; }
        held_ = carrying_ = fixed_ = false;
        part_ = 0;
        if (placing_since_) { touching_ = true; return; }
    }
    // Main libre, le decor l'arretait peut-etre ; fermee, elle ne l'est plus. Compter l'effort a partir de maintenant, sinon
    // la prise tirerait toute seule de cet ecart.
    if (held_ && fresh_) {
        fresh_ = false;
        const auto* v = part_ ? find(part_) : nullptr;
        start_ = fixed_ ? minus(at, anchor_) : v && (v->part->kind == parts::SLIDER || v->part->kind == parts::STICK) ? apply(v->back, at) : at;
        start_grip_ = hand.grip;
    }
    // Bras tendu bien au-dela de la prise : elle echappe, plutot que d'etirer la main. Rouvrir la main pour reprendre.
    const auto slip = [&] { held_ = fixed_ = wrapped_ = false; part_ = 0; acted_at_ = closed_at_ = 0; pulse_ = 0.5f; };
    if (held_ && fixed_) {
        target_ = {anchor_.x + aside_.x, anchor_.y + aside_.y, anchor_.z + aside_.z};
        pull_ = minus(minus(at, anchor_), start_);  // start_ : ecart entre la main et sa prise au depart
        // Longer une coque : au bout du bras, la main se repose plus loin, sans lacher.
        if (const double side = std::hypot(pull_.x, pull_.z); wet_ && !rungs_ && side > 0.28 && side > 1.2 * std::abs(pull_.y) && touch_.on && !touch_.loose && !touch_.soft) {
            taken_ = touch_;
            anchor_ = touch_.point;
            anchor_local_ = touch_.local;
            start_ = minus(at, anchor_);
            pull_ = {};
            target_ = anchor_;
            pulse_ = 0.3f;
            wrapped_ = false;
            wrap_around(hand, *things_);
            return;
        }
        if (cam::length(pull_) > (rungs_ ? 0.95 : 0.45)) slip();
        return;
    }
    // En donnant la barre, le jeu avance le corps de 40 cm : laisser a la main le temps de suivre.
    const bool post = held_ && part_ && kept_ && kept_->kind >= parts::WHEEL;
    if (held_ && part_ && wrapped_ && !(post && (kept_->kind == parts::STICK || now - closed_at_ < 4000)) && cam::length(minus(at, hand::position(hung_ * wrap_))) > (kept_ && kept_->kind == parts::CRANK ? 0.75 : post ? 0.60 : 0.40)) { slip(); return; }
    if (dropping_until_) {
        if (now < dropping_until_) { spring(); return; }
        dropping_until_ = 0;
        acted_at_ = 0;
    }
    if (held_ && has_item_) {  // equipement pris : relacher la touche, et viser de nouveau avec le rayon
        if (now - acted_at_ > TAP) { acted_at_ = 0; touching_ = false; }
        return;
    }
    if (held_) {
        if (part_) { if (const auto* v = find(part_)) { if (v->part->kind == parts::SLIDER) push_slider(*v, at, now, around); else hold_part(*v, hand, now, around); if (v->part->kind != parts::WHEEL) hung_ = v->place * parts::motion(*v->part, motion_.value, motion_.side); } }
        else {
            carrying_ = carrying_ || carrying;
            // Le jeu n'en veut pas, ou il l'a perdu en route : ouvrir puis refermer la main pour reessayer.
            if (missed) {
                const bool had = carrying_;
                if (!had) { if (refused_.size() > 20) refused_.clear(); refused_.push_back(taken_.key); }
                carrying_ = held_ = false;
                acted_at_ = closed_at_ = 0;
                pulse_ = 0.15f;
                if (had && !bodily_) { dropping_until_ = now + 150; acted_at_ = now; }  // il le tient toujours : le lui faire lacher, sinon il flotte
                return;
            }
            // Objet porte : le jeu le tient devant le regard du personnage, donc viser la ou va la main.
            const Vec3 way = minus(at, start_);
            target_ = {start_target_.x + way.x, start_target_.y + way.y, start_target_.z + way.z};
        }
        return;
    }

    // --- Appui bref en cours : garder la visee jusqu'a ce qu'il soit parti ---
    if (brief_) {
        touching_ = true;
        spring();
        if (acted_at_ && now - acted_at_ < 1200) return;
        brief_ = pressing_ = false;
        acted_at_ = 0;
    }

    // --- Bouton du jeu, sous le bout du doigt ---
    const parts::Visible* button = nullptr;
    double depth = 0, closest_button = 1;
    for (const auto& v : around) {
        if (v.part->kind != parts::BUTTON) continue;
        const Vec3 p = minus(apply(v.back, tip), v.part->a);
        const double side = (std::max)(std::abs(p.x) - v.part->half_x, std::abs(p.z) - v.part->half_z), above = cam::dot(p, v.part->normal) - TIP;
        // Doigt deja enfonce : le garder meme s'il depasse la course.
        if (side > 0.015 || above > 0.08 || above < (pressing_ && v.id == part_ ? -0.12 : -0.05)) continue;
        const double d = (std::max)(0.0, side) + std::abs(above);
        if (d < closest_button) { closest_button = d; button = &v; depth = above < 0.012 ? (std::max)(-above, pushed_) : -above; }  // touche au ras de son cadre : c'est lui qui arrete le doigt
    }
    if (button) {
        touching_ = true;
        target_ = aim_at(*button, button->part->a, around, eyes_);
        motion_ = {button->id, (std::max)(0.0, (std::min)(button->part->travel, depth))};
        if (!pressing_ && depth > PRESSED) { pressing_ = true; part_ = button->id; acted_at_ = 0; act(now); }
        else if (pressing_ && depth < PRESSED / 2 && now - acted_at_ > TAP) { pressing_ = false; part_ = 0; acted_at_ = 0; pulse_ = 0.3f; }
        tip_was_ = true;
        return;
    }

    // Le doigt a quitte son bouton, meme d'un coup : la main est de nouveau libre.
    if (pressing_ && now - acted_at_ > TAP) { pressing_ = false; part_ = 0; acted_at_ = 0; }

    // --- Poignee a portee ? ---
    const parts::Visible* near_handle = nullptr;
    bool on_door = false, tip_on_door = false;
    double nearest = REACH;
    // Paume, base et bout de l'index.
    constexpr int POINTS = 3;
    const Vec3 mine[POINTS] = {at, hand.has_joints ? hand::position(hand.joints[hand::INDEX_PROXIMAL]) : hand::position(hand.aim), tip};
    for (const auto& v : around) {
        if (!handle(v)) continue;
        for (int i = 0; i < POINTS; ++i) {
            const Vec3 p = mine[i];
            const double d = cam::length(minus(apply(v.place, v.part->nearest(apply(v.back, p))), p)) - (v.part->kind == parts::KNOB ? (std::min)(0.05, v.part->half_x) : v.part->kind >= parts::WHEEL || v.part->kind == parts::KEY || v.part->kind == parts::SLIDER ? 0.035 : v.part->kind == parts::ITEM ? 0.075 : 0);  // au casque, la main se ferme souvent 6 a 9 cm trop tot
            if (d < nearest) { nearest = d; near_handle = &v; }
            if (v.part->kind >= parts::KEY) continue;  // seules les portes reservent leur panneau
            const Vec3 q = apply(v.back, p);
            constexpr double edge = 0.10;
            if (q.x > v.model->lo.x - edge && q.x < v.model->hi.x + edge && q.y > v.model->lo.y - edge && q.y < v.model->hi.y + edge && q.z > v.model->lo.z - edge && q.z < v.model->hi.z + edge) { on_door = true; tip_on_door |= i == POINTS - 1; }
        }
    }
    // Une porte qui a une poignee ne s'ouvre que par elle.
    const bool surface = touch_.on && !on_door;
    touching_ = near_handle || surface;
    roams_ = near_handle && seated_ && near_handle->part->roams;
    if (near_handle) target_ = aim_at(*near_handle, near_handle->part->rim() ? near_handle->part->pivot : near_handle->part->nearest(apply(near_handle->back, at)), around, eyes_);
    else if (surface) target_ = touch_.aim;

    // --- Interrupteur du monde : le toucher, du doigt ou de la main ---
    if (!on_switch_) switch_was_ = false;
    else if (!switch_was_ && !near_handle && !on_door && (pushed_ > 0.004 || (closed && now - closed_at_ < LATE))) {
        switch_was_ = tip_was_ = control_was_ = brief_ = pressing_ = true;
        part_ = 0;
        target_ = world_->aim(size_t(near_switch_), eyes_, switch_point_);
        act(now);
        return;
    }
    if (on_switch_ && switch_was_) return;  // la main doit s'en ecarter pour recommencer

    // --- Etabli, achat, penderie : la main a cote, et la gachette. Toucher leur surface du bout de l'index demandait de viser au centimetre ---
    const bool pulled = usable && hand.trigger > (trigger_was_ ? 0.3f : 0.6f), fires = pulled && !trigger_was_;
    trigger_was_ = pulled;
    if (const places::Switch* box = near_switch(); box && box->kind && fires && !armed_ && !pressing_ && !near_handle && !on_door) {
        pressing_ = brief_ = tip_was_ = true;
        part_ = 0;
        target_ = world_->aim(size_t(near_switch_), eyes_, tip);
        act(now);
    }

    // --- Appui de l'index sur un objet inconnu : interrupteur mural, ecran ---
    const bool tip_on = tip_on_surface_ && !tip_on_door && !near_handle;
    const bool pushes = tip_on_control_ && !control_was_ && !tip_on_door && !near_handle;
    if (!tip_on_surface_ || tip_on_control_) control_was_ = tip_on_control_;  // le doigt doit ressortir pour recommencer
    if (!pressing_ && (pushes || (tip_on && !tip_was_ && !tip_on_control_ && pointing(hand) && now - closed_at_ > LATE))) { pressing_ = brief_ = true; part_ = 0; target_ = tip_point_; act(now); }
    tip_was_ = tip_on;  // une seule fois tant que le doigt n'est pas ressorti
    if (pressing_) { spring(); return; }

    if (closed && touching_ && now - closed_at_ < (high_ || wet_ ? LATE_HIGH : LATE)) {
        held_ = fresh_ = true;
        part_ = near_handle ? near_handle->id : 0;
        kept_ = near_handle ? near_handle->part : nullptr;
        turned_from_ = at;
        turning_until_ = 0;
        start_ = near_handle && (near_handle->part->kind == parts::SLIDER || near_handle->part->kind == parts::STICK) ? apply(near_handle->back, at) : at;
        start_target_ = target_;
        start_grip_ = hand.grip;
        direction_ = 0;
        has_item_ = false;
        fixed_ = !near_handle && !touch_.loose;
        taken_ = touch_;
        if (fixed_) {
            anchor_ = touch_.point;
            anchor_local_ = touch_.local;
            start_ = minus(at, anchor_);
            pull_ = {};
            aside_ = {};
            const places::Ladder* known = nullptr;
            if (world_) for (const places::Ladder& l : world_->near_ladders()) if (l.has(anchor_)) known = &l;
            if (known) {
                rungs_ = sure_ = true;
                edge_ = known->top(anchor_);
                into_ = known->into();
                aside_ = minus(known->middle(anchor_), anchor_);
            } else {
                const bool building = world_ && world_->built(touch_.at);  // rambarde, etagere
                const enfold::Ladder ladder = building ? enfold::Ladder{} : enfold::ladder_at(*things_, touch_.point);
                sure_ = ladder.found && (!wet_ || ladder.steps >= 3);  // les reliefs d'une coque ressemblent a deux barreaux
                rungs_ = sure_ || high_;
                // Vue de trop biais, elle n'est pas reconnue : plus rien au-dessus de cette prise ? C'est le haut.
                edge_ = ladder.found ? ladder.top : high_ && !solid::touch(*things_, {anchor_.x, anchor_.y + 0.35, anchor_.z}, 0.12).on;
                into_ = ladder.found || !high_ ? ladder.into : Vec3{};
            }
        } else if (!near_handle) {  // petit objet : pris tout de suite, par son corps physique si on l'a trouve, sinon par la touche du jeu
            bodily_ = touch_.key == PASSED || (movable_ && *movable_ && (*movable_)(touch_.at));
            if (!bodily_) act(now);
        }
        wrapped_ = false;
        if (!near_handle) wrap_around(hand, *things_);
        else if (near_handle->part->kind != parts::ITEM) wrap_part(*near_handle, hand);
        if (near_handle && near_handle->part->kind == parts::WHEEL) note_wheel(*near_handle, at);
        if (near_handle && near_handle->part->kind == parts::STICK) push_stick(*near_handle, at);
        pulse_ = 0.35f;
        key_turned_ = false;
        if (near_handle && near_handle->part->kind == parts::ITEM) { act(now); took_item_ = has_item_ = true; }
        return;
    }
    spring();
}
