#include "core/wrap.hpp"
#include "core/gestures.hpp"
#include <algorithm>
#include <cmath>

using cam::Vec3;
using hand::minus;
namespace {
Vec3 plus(Vec3 a, Vec3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
Vec3 unit(Vec3 v) { const double s = cam::length(v); return s > 1e-12 ? cam::scale(v, 1 / s) : Vec3{0, 1, 0}; }
Vec3 column(const cam::Mat4& m, int c) { return {m.at(0, c), m.at(1, c), m.at(2, c)}; }
Vec3 apply(const cam::Mat4& m, Vec3 p) {
    return {m.at(0, 0) * p.x + m.at(0, 1) * p.y + m.at(0, 2) * p.z + m.at(0, 3), m.at(1, 0) * p.x + m.at(1, 1) * p.y + m.at(1, 2) * p.z + m.at(1, 3),
            m.at(2, 0) * p.x + m.at(2, 1) * p.y + m.at(2, 2) * p.z + m.at(2, 3)};
}
// Distance le long d'un rayon ; -1 : il manque le triangle.
double along(const solid::Triangle& t, Vec3 from, Vec3 way) {
    const Vec3 u = minus(t.b, t.a), v = minus(t.c, t.a), p = cam::cross(way, v);
    const double d = cam::dot(u, p);
    if (std::abs(d) < 1e-12) return -1;
    const Vec3 s = minus(from, t.a), q = cam::cross(s, u);
    const double a = cam::dot(s, p) / d, b = cam::dot(way, q) / d;
    return a < -1e-6 || b < -1e-6 || a + b > 1 + 1e-6 ? -1 : cam::dot(v, q) / d;
}
}  // namespace

std::vector<solid::Triangle> enfold::around(const solid::Thing& thing, Vec3 point, double radius, size_t most) {
    const Vec3 p = apply(thing.back, point), r{radius, radius, radius};
    std::vector<solid::Triangle> found, out;
    thing.mesh->near_box(minus(p, r), plus(p, r), found);
    for (const solid::Triangle& t : found) {
        if (cam::length(minus(solid::closest_on(t, p), p)) > radius) continue;
        out.push_back({apply(thing.place, t.a), apply(thing.place, t.b), apply(thing.place, t.c)});
        if (out.size() >= most) break;
    }
    return out;
}

static enfold::Bar bar_from(const std::vector<solid::Triangle>& near, Vec3 touched, Vec3 from) {
    using enfold::Bar;
    Vec3 point = touched;
    Bar bar;
    // Epaisseur : traverser l'objet depuis la main. Plus de 7 cm : un mur, une caisse, pas une barre.
    // Tout droit, a partir de la face qui regarde la main : de biais, une plaque passerait pour une barre.
    const Vec3 back = unit(minus(from, point));
    Vec3 in;
    double facing = 0.2;
    for (const solid::Triangle& t : near) {
        if (cam::length(minus(solid::closest_on(t, touched), touched)) > 0.001) continue;
        Vec3 n = unit(cam::cross(minus(t.b, t.a), minus(t.c, t.a)));
        if (cam::dot(n, back) < 0) n = cam::scale(n, -1);
        if (const double d = cam::dot(n, back); d > facing) {
            facing = d;
            in = cam::scale(n, -1);
            // Main au-dessus ou au-dessous : le point le plus proche est une arete, et une droite qui longe l'arete ne
            // traverse rien. Rentrer un peu dans la face.
            const Vec3 middle{(t.a.x + t.b.x + t.c.x) / 3 - touched.x, (t.a.y + t.b.y + t.c.y) / 3 - touched.y, (t.a.z + t.b.z + t.c.z) / 3 - touched.z};
            point = plus(touched, cam::scale(middle, (std::min)(0.3, 0.01 / (std::max)(1e-6, cam::length(middle)))));
        }
    }
    if (facing <= 0.2) return bar;
    double exit = -1;
    for (const solid::Triangle& t : near) { const double d = along(t, point, in); if (d > 0.004 && d < 0.07 && (exit < 0 || d < exit)) exit = d; }
    if (exit < 0) return bar;
    // Direction : la plus longue arete tout pres du contact.
    double longest = 0.08;
    Vec3 axis;
    for (const solid::Triangle& t : near) {
        if (cam::length(minus(solid::closest_on(t, point), point)) > 0.025) continue;
        for (const auto& [a, b] : {std::pair{t.a, t.b}, {t.b, t.c}, {t.c, t.a}}) if (const double d = cam::length(minus(b, a)); d > longest) { longest = d; axis = minus(b, a); }
    }
    if (longest <= 0.08) return bar;
    axis = unit(axis);
    // La diagonale d'une face longue est presque dans l'axe : la redresser contre l'epaisseur.
    const double lean = cam::dot(axis, in);
    if (std::abs(lean) > 0.8) return bar;
    axis = unit({axis.x - in.x * lean, axis.y - in.y * lean, axis.z - in.z * lean});
    bar.found = true;
    bar.axis = axis;
    bar.thickness = exit;
    bar.center = plus(point, cam::scale(in, exit / 2));
    // Recentrer : la main arrive souvent de biais. Autant de matiere de chaque cote, dans les deux sens.
    const Vec3 across = unit(cam::cross(axis, in)), through = cam::cross(across, axis);
    for (const Vec3 way : {through, across, through}) {
        double ahead = -1, behind = -1;
        bool onto_face = false;  // point pose sur une face : rien de ce cote-la
        for (const solid::Triangle& t : near) {
            const double d = along(t, bar.center, way), e = along(t, bar.center, cam::scale(way, -1));
            if (d > 1e-5 && (ahead < 0 || d < ahead)) ahead = d;
            if (e > 1e-5 && (behind < 0 || e < behind)) behind = e;
            onto_face |= std::abs(d) <= 1e-5 || std::abs(e) <= 1e-5;
        }
        if (onto_face) (ahead < 0 ? ahead : behind) = (std::max)(0.0, ahead < 0 ? ahead : behind);
        if (ahead < 0 || behind < 0 || ahead + behind > 0.09) return {};  // mince dans un seul sens : une plaque
        bar.center = plus(bar.center, cam::scale(way, (ahead - behind) / 2));
    }
    return bar;
}

enfold::Bar enfold::bar_at(const std::vector<solid::Triangle>& near, Vec3 point, Vec3 from) {
    const Bar bar = bar_from(near, point, from);
    // Paume deja dans le barreau : le regarder depuis l'autre cote de cette face.
    return bar.found || cam::length(minus(from, point)) > 0.03 ? bar : bar_from(near, point, minus(plus(point, point), from));
}

solid::Touch enfold::nearest_bar(const std::vector<solid::Thing>& things, Vec3 palm, double reach, const std::vector<unsigned>& fixed) {
    solid::Touch best;
    best.distance = reach;
    for (const solid::Thing& thing : things) {
        if (thing.soft || (thing.loose() && std::find(fixed.begin(), fixed.end(), thing.key) == fixed.end())) continue;
        const auto near = around(thing, palm, reach);
        struct Place { double distance; Vec3 at; const solid::Triangle* face; };
        std::vector<Place> places;
        for (const solid::Triangle& t : near) { const Vec3 q = solid::closest_on(t, palm); places.push_back({cam::length(minus(q, palm)), q, &t}); }
        std::sort(places.begin(), places.end(), [](const Place& a, const Place& b) { return a.distance < b.distance; });
        // Derriere un barreau, une plaque faite de dizaines de triangles est plus proche que lui : l'ecarter d'un coup.
        std::vector<std::pair<Vec3, double>> flats;
        int tries = 0;
        for (const Place& place : places) {
            if (place.distance >= best.distance || tries >= 16) break;
            const solid::Triangle& t = *place.face;
            const Vec3 normal = unit(cam::cross(minus(t.b, t.a), minus(t.c, t.a)));
            const double offset = cam::dot(normal, t.a);
            if (std::any_of(flats.begin(), flats.end(), [&](const auto& f) { const double same = cam::dot(f.first, normal); return std::abs(same) > 0.999 && std::abs(f.second - (same > 0 ? offset : -offset)) < 0.002; })) continue;
            ++tries;
            if (!bar_at(near, place.at, palm).found) { flats.push_back({normal, offset}); continue; }
            best.on = true;
            best.distance = place.distance;
            best.point = best.aim = place.at;
            best.local = apply(thing.back, best.point);
            best.key = thing.key;
            best.buffer = thing.buffer;
            best.size = thing.size();
            for (int k = 0; k < 3; ++k) best.at[k] = thing.at[k];
            best.origin = {thing.place.at(0, 3), thing.place.at(1, 3), thing.place.at(2, 3)};
            break;
        }
    }
    return best;
}

enfold::Ladder enfold::ladder_at(const std::vector<solid::Thing>& things, Vec3 point) {
    // Rayons horizontaux, des yeux vers la prise, a chaque centimetre de hauteur : un barreau en arrete quelques-uns de
    // suite, puis vient un vide. Un mur les arrete tous. Aussi un peu a cote : la main peut tenir le montant.
    constexpr int SPAN = 62;               // centimetres au-dessus et au-dessous
    constexpr double AHEAD = 0.10, DEEP = 0.17;
    const double size = (std::max)(1e-6, std::hypot(point.x, point.z));
    const Vec3 way{point.x / size, 0, point.z / size}, side{-way.z, 0, way.x};
    std::vector<solid::Triangle> near;
    for (const solid::Thing& thing : things) { const auto more = around(thing, point, SPAN / 100.0 + 0.05); near.insert(near.end(), more.begin(), more.end()); }
    // Une etagere aussi arrete les rayons tous les 25 cm. Mais 9 cm derriere son bord, il y a encore la planche ; derriere un
    // barreau, on passe le pied.
    constexpr double FOOT = 0.09;
    const auto first = [&](Vec3 from, Vec3 toward, double most, const solid::Triangle** face = nullptr) {
        double nearest = most;
        for (const solid::Triangle& t : near) if (const double d = along(t, from, toward); d >= 0 && d < nearest) { nearest = d; if (face) *face = &t; }
        return nearest;
    };
    const auto shelf = [&](Vec3 from, int thick, Vec3& into) {  // from : a hauteur du milieu, en avant du bord
        const solid::Triangle* face = nullptr;
        const double edge = first(from, way, DEEP, &face), half = thick / 200.0 + 0.02;
        if (!face) return false;
        // Droit derriere cette face, meme vue de biais : de cote, on tomberait sur l'attache du barreau.
        Vec3 in = cam::cross(minus(face->b, face->a), minus(face->c, face->a));
        const double flat = std::hypot(in.x, in.z);
        in = flat > 1e-9 ? cam::scale({in.x, 0, in.z}, (cam::dot(in, way) < 0 ? -1 : 1) / flat) : way;
        into = plus(into, in);
        return first({from.x + way.x * edge + in.x * FOOT, from.y + half, from.z + way.z * edge + in.z * FOOT}, {0, -1, 0}, 2 * half) < 2 * half;
    };
    Ladder best;
    for (double across : {0.0, 0.12, -0.12}) {
        std::vector<double> rungs;
        Vec3 into;
        int run = 0;
        for (int cm = -SPAN; cm <= SPAN + 1; ++cm) {
            const Vec3 from{point.x + side.x * across - way.x * AHEAD, point.y + cm / 100.0, point.z + side.z * across - way.z * AHEAD};
            const bool stopped = cm <= SPAN && std::any_of(near.begin(), near.end(), [&](const solid::Triangle& t) { const double d = along(t, from, way); return d >= 0 && d < DEEP; });
            if (stopped) ++run;
            else {
                const double middle = (cm - 1 - (run - 1) / 2.0) / 100;
                if (run && run <= 10 && !shelf({from.x, point.y + middle, from.z}, run, into)) rungs.push_back(middle);
                run = 0;
            }
        }
        Ladder here;
        const double straight = std::hypot(into.x, into.z);
        here.into = straight > 0.1 ? cam::scale(into, 1 / straight) : way;
        bool held = false;
        for (size_t i = 0; i < rungs.size(); ++i) { held |= std::abs(rungs[i]) < 0.08; if (i) { const double gap = rungs[i] - rungs[i - 1]; here.found |= gap > 0.14 && gap < 0.46; } }
        for (size_t i = 1, steps = 1; i < rungs.size(); ++i) {  // barreaux a pas egal, d'affilee
            const double gap = rungs[i] - rungs[i - 1];
            steps = gap > 0.14 && gap < 0.46 && (steps == 1 || std::abs(gap - (rungs[i - 1] - rungs[i - 2])) < 0.05) ? steps + 1 : 1;
            here.steps = (std::max)(here.steps, int(steps));
        }
        here.top = here.found && std::none_of(rungs.begin(), rungs.end(), [](double h) { return h > 0.12; });
        if (here.found && (held || !best.found)) best = here;
        if (here.found && held) break;     // la colonne ou est la main fait foi
    }
    return best;
}

cam::Mat4 enfold::onto(const Bar& bar, const cam::Mat4& grip) {
    const Vec3 z = column(grip, 2), want = cam::dot(z, bar.axis) < 0 ? cam::scale(bar.axis, -1) : bar.axis;
    // Rotation la plus courte de z vers l'axe.
    const Vec3 turn = cam::cross(z, want);
    const double c = cam::dot(z, want);
    cam::Mat4 out = cam::pose(turn.x, turn.y, turn.z, 1 + c, {}) * grip;
    const Vec3 at = hand::position(grip);
    const double t = cam::dot(minus(at, bar.center), bar.axis);  // garder la place le long de la barre
    out.at(0, 3) = bar.center.x + bar.axis.x * t;
    out.at(1, 3) = bar.center.y + bar.axis.y * t;
    out.at(2, 3) = bar.center.z + bar.axis.z * t;
    return out;
}

namespace {
constexpr double SKIN = 0.009;  // demi-epaisseur d'un doigt
constexpr int KNUCKLE[5] = {hand::THUMB_METACARPAL, hand::INDEX_PROXIMAL, hand::MIDDLE_PROXIMAL, hand::RING_PROXIMAL, hand::LITTLE_PROXIMAL};
// Triangles et la boule qui entoure chacun : ecarter d'un coup ceux qui sont loin du doigt.
class Skin {
public:
    explicit Skin(const std::vector<solid::Triangle>& near) {
        for (const solid::Triangle& t : near) {
            const Vec3 c = cam::scale(plus(plus(t.a, t.b), t.c), 1 / 3.0);
            balls_.push_back({c, (std::max)({cam::length(minus(t.a, c)), cam::length(minus(t.b, c)), cam::length(minus(t.c, c))}) + SKIN, &t});
        }
    }
    bool pokes(Vec3 p) const {
        for (const Ball& b : balls_) {
            const Vec3 d = minus(p, b.at);
            if (cam::dot(d, d) < b.reach * b.reach && cam::length(minus(solid::closest_on(*b.face, p), p)) < SKIN) return true;
        }
        return false;
    }
    // La phalange qui va de l'articulation « joint » a la suivante touche-t-elle ? Le pouce n'en a que deux qui plient.
    bool phalanx(const hand::Hand& h, int finger, int joint) const {
        const Vec3 a = hand::position(h.joints[KNUCKLE[finger] + joint]), b = hand::position(h.joints[KNUCKLE[finger] + joint + 1]);
        return pokes(cam::scale(plus(a, b), 0.5)) || pokes(b);
    }
private:
    struct Ball { Vec3 at; double reach; const solid::Triangle* face; };
    std::vector<Ball> balls_;
};
}  // namespace

enfold::Bends enfold::close_on(const std::vector<solid::Triangle>& near, const cam::Mat4& grip, bool left, bool bar) {
    constexpr int STEPS = 44;
    const Skin skin(near);
    bool lies[5] = {};  // sa premiere phalange touchait deja, main ouverte
    const float open = bar ? 0.0f : -0.1f;  // tendu, un peu en arriere
    const auto level = [&](int s) { return open + (1 - open) * float(s) / STEPS; };
    Bends out;
    int free[5] = {};  // premiere articulation encore libre : une phalange qui touche arrete la sienne et les precedentes
    hand::Hand h;
    h.visible = true;
    h.grip = grip;
    for (int s = 0; s <= STEPS; ++s) {
        Bends now = out;
        for (int f = 0; f < 5; ++f) for (int j = free[f]; j < 3; ++j) now.curls.at[f][j] = level(s);
        gestures::imagine_joints(h, left, nullptr, &now.curls);
        for (int f = 0; f < 5; ++f) {
            // Une barre calee dans la paume touche deja la premiere phalange : ce sont les deux autres qui arretent le doigt.
            if (!s) lies[f] = bar || skin.phalanx(h, f, 0);
            int touched = -1;
            for (int j = lies[f] ? 1 : 0; j < 3; ++j) if (j >= free[f] && skin.phalanx(h, f, j)) touched = j;
            for (int j = free[f]; j <= touched; ++j) out.curls.at[f][j] = (std::max)(level((std::max)(0, s - 1)), !bar ? -0.1f : j ? 0.10f : 0.22f);
            free[f] = (std::max)(free[f], touched + 1);
        }
    }
    // Un doigt qui ne rencontre rien suit son voisin, au lieu de se fermer dans le vide. Celui dont seul le bout est libre finit son geste.
    for (int f = 0; f < 5; ++f) {
        if (free[f] == 0) {
            int beside = -1;
            for (int g : {f - 1, f + 1, f - 2, f + 2}) if (!bar && beside < 0 && f && g > 0 && g < 5 && free[g]) beside = g;
            for (int j = 0; j < 3; ++j) out.curls.at[f][j] = beside > 0 ? (std::min)(1.0f, out.curls.at[beside][j] + 0.08f) : f || bar ? 1.0f : 0.6f;
        } else for (int j = free[f]; j < 3; ++j) out.curls.at[f][j] = 1;
    }
    return out;
}

bool enfold::rest_on(const std::vector<solid::Triangle>& near, const cam::Mat4& grip, bool left, Bends& bends) {
    constexpr int STEPS = 9;
    constexpr float MOST = 0.62f;  // au-dela, ce serait fermer la main
    const Skin skin(near);
    hand::Hand h;
    h.visible = true;
    h.grip = grip;
    bool found[5] = {}, any = false;
    Bends out;
    for (int s = 0; s <= STEPS; ++s) {
        Bends now;
        now.all(-0.12f + (MOST + 0.12f) * float(s) / STEPS);  // de tendu, un peu en arriere, a mi-ferme
        gestures::imagine_joints(h, left, nullptr, &now.curls);
        for (int f = 0; f < 5; ++f) {
            if (found[f] || !(skin.phalanx(h, f, 2) || skin.phalanx(h, f, 1))) continue;
            found[f] = any = true;
            for (int j = 0; j < 3; ++j) out.curls.at[f][j] = now.curls.at[f][j];
        }
    }
    if (any) for (int f = 0; f < 5; ++f) if (found[f]) for (int j = 0; j < 3; ++j) bends.curls.at[f][j] = out.curls.at[f][j];
    return any;
}

cam::Mat4 enfold::blend(const cam::Mat4& a, const cam::Mat4& b, double t) {
    cam::Mat4 m;
    for (int c = 0; c < 4; ++c) for (int l = 0; l < 3; ++l) m.at(l, c) = a.at(l, c) + (b.at(l, c) - a.at(l, c)) * t;
    const double way = cam::dot(cam::cross(column(a, 0), column(a, 1)), column(a, 2)) < 0 ? -1 : 1;  // le monde du jeu est un reflet : le garder
    const Vec3 z = unit(column(m, 2)), x = cam::scale(unit(cam::cross(column(m, 1), z)), way), y = cam::scale(cam::cross(z, x), way);
    for (int l = 0; l < 3; ++l) { m.at(l, 0) = l == 0 ? x.x : l == 1 ? x.y : x.z; m.at(l, 1) = l == 0 ? y.x : l == 1 ? y.y : y.z; m.at(l, 2) = l == 0 ? z.x : l == 1 ? z.y : z.z; }
    return m;
}
