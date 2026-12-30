#include "core/fit_hand.hpp"
#include <algorithm>
#include <array>
#include <cmath>

using cam::Vec3;
namespace {
constexpr double CELL = 0.0105, BAND = 0.028, SKIN = 0.009, PAD = 0.013;  // metres : case, distance connue autour de la surface, doigt, paume
constexpr int SIDE = 46, LEVELS = 14;
constexpr double TURN = 1.4;  // ce que coute un radian de rotation : un doigt bien pose en vaut un
Vec3 plus(Vec3 a, Vec3 b, double k = 1) { return {a.x + b.x * k, a.y + b.y * k, a.z + b.z * k}; }
Vec3 column(const cam::Mat4& m, int c) { return {m.at(0, c), m.at(1, c), m.at(2, c)}; }

// Distance a la surface, calculee une fois sur une grille : la lire ensuite ne coute presque rien.
class Field {
public:
    Field(const std::vector<solid::Triangle>& near, Vec3 middle) : low_(plus(middle, {1, 1, 1}, -CELL * SIDE / 2)), far_(SIDE * SIDE * SIDE, float(BAND)) {
        for (const solid::Triangle& t : near) {
            int from[3], to[3];
            const double a[3] = {t.a.x, t.a.y, t.a.z}, b[3] = {t.b.x, t.b.y, t.b.z}, c[3] = {t.c.x, t.c.y, t.c.z}, o[3] = {low_.x, low_.y, low_.z};
            for (int k = 0; k < 3; ++k) {
                from[k] = (std::max)(0, int(std::ceil((std::min)({a[k], b[k], c[k]}) / CELL - o[k] / CELL - BAND / CELL)));
                to[k] = (std::min)(SIDE - 1, int(std::floor((std::max)({a[k], b[k], c[k]}) / CELL - o[k] / CELL + BAND / CELL)));
            }
            Vec3 n = cam::cross(hand::minus(t.b, t.a), hand::minus(t.c, t.a));
            const double size = cam::length(n);
            if (size < 1e-12) continue;
            n = cam::scale(n, 1 / size);
            for (int z = from[2]; z <= to[2]; ++z) for (int y = from[1]; y <= to[1]; ++y) for (int x = from[0]; x <= to[0]; ++x) {
                const Vec3 p{low_.x + x * CELL, low_.y + y * CELL, low_.z + z * CELL};
                float& known = far_[size_t((z * SIDE + y) * SIDE + x)];
                if (std::abs(cam::dot(n, hand::minus(p, t.a))) >= known) continue;  // meme son plan est plus loin
                known = (std::min)(known, float(cam::length(hand::minus(solid::closest_on(t, p), p))));
            }
        }
    }
    double at(Vec3 p) const {
        const double x = (p.x - low_.x) / CELL, y = (p.y - low_.y) / CELL, z = (p.z - low_.z) / CELL;
        if (!(x >= 0 && y >= 0 && z >= 0 && x < SIDE - 1 && y < SIDE - 1 && z < SIDE - 1)) return BAND;
        const int i = int(x), j = int(y), k = int(z);
        const double u = x - i, v = y - j, w = z - k;
        const float* c = &far_[size_t((k * SIDE + j) * SIDE + i)];
        const auto row = [&](size_t s) { return c[s] + (c[s + 1] - c[s]) * u; };
        const double a = row(0) + (row(SIDE) - row(0)) * v, b = row(SIDE * SIDE) + (row(SIDE * SIDE + SIDE) - row(SIDE * SIDE)) * v;
        return a + (b - a) * w;
    }
    Vec3 away(Vec3 p) const {  // direction qui s'ecarte de la surface
        const Vec3 g{at({p.x + CELL, p.y, p.z}) - at({p.x - CELL, p.y, p.z}), at({p.x, p.y + CELL, p.z}) - at({p.x, p.y - CELL, p.z}), at({p.x, p.y, p.z + CELL}) - at({p.x, p.y, p.z - CELL})};
        const double size = cam::length(g);
        return size > 1e-9 ? cam::scale(g, 1 / size) : Vec3{};
    }
private:
    Vec3 low_;
    std::vector<float> far_;
};

// La main dans son propre repere, a chaque degre de fermeture : pour chaque doigt, milieu de la phalange du milieu, puis de celle du bout, et le bout.
struct Shapes { Vec3 finger[LEVELS][5][4], palm[15]; };
const Shapes& shapes(bool left) {
    static const std::array<Shapes, 2> both = [] {
        std::array<Shapes, 2> out;
        constexpr int first[5] = {hand::THUMB_METACARPAL, hand::INDEX_PROXIMAL, hand::MIDDLE_PROXIMAL, hand::RING_PROXIMAL, hand::LITTLE_PROXIMAL};
        for (int side = 0; side < 2; ++side) for (int l = 0; l < LEVELS; ++l) {
            hand::Hand h;
            gestures::Curls curls;
            for (auto& f : curls.at) for (float& j : f) j = -0.1f + 1.1f * float(l) / (LEVELS - 1);
            gestures::imagine_joints(h, side == 0, nullptr, &curls);
            for (int f = 0; f < 5; ++f) {
                const Vec3 a = hand::position(h.joints[first[f] + 1]), b = hand::position(h.joints[first[f] + 2]), c = hand::position(h.joints[first[f] + 3]);
                out[side].finger[l][f][0] = cam::scale(plus(a, b), 0.5);
                out[side].finger[l][f][1] = b;
                out[side].finger[l][f][2] = cam::scale(plus(b, c), 0.5);
                out[side].finger[l][f][3] = c;
            }
            if (l) continue;
            // Toute la paume : la, puis chaque racine de doigt, le milieu de chaque os de la main, et le milieu de chaque premiere phalange.
            int n = 0;
            out[side].palm[n++] = hand::position(h.joints[hand::PALM]);
            out[side].palm[n++] = hand::position(h.joints[hand::THUMB_PROXIMAL]);
            out[side].palm[n++] = cam::scale(plus(hand::position(h.joints[hand::THUMB_METACARPAL]), hand::position(h.joints[hand::THUMB_PROXIMAL])), 0.5);
            for (int f = 1; f < 5; ++f) {
                const Vec3 a = hand::position(h.joints[first[f] - 1]), b = hand::position(h.joints[first[f]]), c = hand::position(h.joints[first[f] + 1]);
                out[side].palm[n++] = b;
                out[side].palm[n++] = cam::scale(plus(a, b), 0.5);
                out[side].palm[n++] = cam::scale(plus(b, c), 0.5);
            }
        }
        return out;
    }();
    return both[left ? 0 : 1];
}

struct Try { double score = -1e9; cam::Mat4 grip; bool clasped = false; };
Vec3 put(const cam::Mat4& m, Vec3 p) {
    return {m.at(0, 0) * p.x + m.at(0, 1) * p.y + m.at(0, 2) * p.z + m.at(0, 3), m.at(1, 0) * p.x + m.at(1, 1) * p.y + m.at(1, 2) * p.z + m.at(1, 3), m.at(2, 0) * p.x + m.at(2, 1) * p.y + m.at(2, 2) * p.z + m.at(2, 3)};
}

// Approcher la main ouverte le long de way jusqu'au contact, fermer les doigts, noter ce qu'ils touchent.
constexpr double PERFECT = 6.7;  // paume, cinq doigts, et le pouce en face
void rate(const Field& field, const std::vector<solid::Triangle>& near, const Shapes& s, cam::Mat4 grip, Vec3 way, double cost, Vec3 real, Try& best) {
    if (PERFECT - cost <= best.score) return;
    constexpr double FROM = 0.09, UNTIL = 0.05, STEP = 0.0015;
    const Vec3 at = hand::position(grip);
    const auto move = [&](double d) { grip.at(0, 3) = at.x + way.x * d; grip.at(1, 3) = at.y + way.y * d; grip.at(2, 3) = at.z + way.z * d; };
    // Place libre devant la main ouverte : avancer d'autant sans rien toucher.
    const auto room = [&] {
        double least = BAND;
        for (const Vec3& p : s.palm) least = (std::min)(least, field.at(put(grip, p)) - PAD);
        for (int f = 0; f < 5 && least > 0; ++f) for (int k = 0; k < 4; ++k) least = (std::min)(least, field.at(put(grip, s.finger[1][f][k])) - SKIN);
        return least;
    };
    double d = -FROM;
    for (;;) {
        move(d);
        const double least = room();
        if (least <= 0) break;
        if (d > UNTIL) return;
        d += (std::max)(STEP, least * 0.9);
    }
    if (d <= -FROM) return;  // deja dedans au depart
    move(d - STEP);
    double score = -cost - 9 * cam::length(hand::minus(hand::position(grip), real));
    if (PERFECT + score <= best.score) return;
    double nearest = BAND;
    for (const Vec3& p : s.palm) nearest = (std::min)(nearest, field.at(put(grip, p)) - PAD);
    score += 0.7 * (std::max)(0.0, 1 - nearest / 0.012);
    static constexpr double WORTH[5] = {1.2, 1, 1, 0.7, 0.5};
    Vec3 facing[5];
    bool on[5] = {};
    for (int f = 0; f < 5; ++f) for (int l = 0; l < LEVELS && !on[f]; ++l) for (int k = 3; k >= 0; --k) {
        const Vec3 p = put(grip, s.finger[l][f][k]);
        if (field.at(p) >= SKIN + 0.001) continue;
        on[f] = true;
        facing[f] = field.away(p);
        score += WORTH[f] * (k == 3 ? 1 : k == 2 ? 0.95 : 0.6) * (l > LEVELS - 3 ? 0.4 : 1);  // un doigt presque ferme serre le vide
        break;
    }
    double opposed = 0;
    if (on[0]) {  // pouce et doigts de part et d'autre : l'objet est tenu, pas seulement touche
        for (int f = 1; f < 5; ++f) if (on[f]) opposed = (std::max)(opposed, -cam::dot(facing[0], facing[f]));
        score += 1.6 * (std::max)(0.0, opposed);
    }
    if (score <= best.score) return;
    // Partie de l'interieur d'un objet epais, elle n'aurait rien rencontre : de la vraie main a celle-ci, puis de la paume a chaque
    // doigt ouvert, ne traverser aucune face.
    const Vec3 palm = put(grip, s.palm[0]);
    const auto through = [&](Vec3 from, Vec3 to) {
        const Vec3 line = hand::minus(to, from);
        for (const solid::Triangle& t : near) {
            const Vec3 u = hand::minus(t.b, t.a), v = hand::minus(t.c, t.a), p = cam::cross(line, v);
            const double k = cam::dot(u, p);
            if (std::abs(k) < 1e-12) continue;
            const Vec3 o = hand::minus(from, t.a), q = cam::cross(o, u);
            const double a = cam::dot(o, p) / k, b = cam::dot(line, q) / k, c = cam::dot(v, q) / k;
            if (a >= 0 && b >= 0 && a + b <= 1 && c > 0 && c < 1) return true;
        }
        return false;
    };
    if (through(real, palm)) return;
    for (int f = 0; f < 5; ++f) if (through(palm, put(grip, s.finger[1][f][1])) || through(put(grip, s.finger[1][f][1]), put(grip, s.finger[1][f][3]))) return;
    best = {score, grip, opposed > 0.5};
}

cam::Mat4 turned(const cam::Mat4& grip, double x, double y, double z) {
    const double angle = std::sqrt(x * x + y * y + z * z);
    if (angle < 1e-9) return grip;
    const double s = std::sin(angle / 2) / angle;
    return grip * cam::pose(x * s, y * s, z * s, std::cos(angle / 2), {});
}
}  // namespace

enfold::Fitted enfold::fit(const std::vector<solid::Triangle>& near, Vec3 touched, const cam::Mat4& grip, bool left) {
    Fitted out;
    if (near.empty()) return out;
    const Field field(near, touched);
    const Shapes& s = shapes(left);
    const Vec3 real = hand::position(grip);
    const double sign = left ? 1 : -1;  // la paume regarde vers sign * x, les doigts vont vers -y, le pouce est du cote -z
    Try best;
    const auto search = [&](const cam::Mat4& from, Vec3 about, std::initializer_list<double> angles, std::initializer_list<double> shifts, double paid) {
        for (double x : angles) for (double y : angles) for (double z : angles) {
            const cam::Mat4 g = turned(from, x, y, z);
            const double cost = paid + TURN * std::sqrt(x * x + y * y + z * z);
            const Vec3 palm = cam::scale(column(g, 0), sign), ahead = cam::scale(column(g, 1), -1), aside = column(g, 2);
            const Vec3 both = cam::scale(plus(palm, ahead), 0.70710678);
            for (const Vec3 way : {palm, ahead, both}) for (double shift : shifts) for (double reach : shifts) {
                // Passer par le point vise : decaler en travers de l'approche.
                const Vec3 other = cam::cross(way, aside);
                cam::Mat4 placed = g;
                const Vec3 at = plus(plus(about, aside, shift), other, reach);
                placed.at(0, 3) = at.x; placed.at(1, 3) = at.y; placed.at(2, 3) = at.z;
                rate(field, near, s, placed, way, cost, real, best);
            }
        }
    };
    search(grip, touched, {0, -0.5, 0.5}, {0, -0.03, 0.03}, 0);
    if (best.score < 1.2) return out;
    for (const double finer : {0.22, 0.09}) {  // affiner autour de la meilleure
        const cam::Mat4 from = best.grip, way = cam::rigid_inverse(grip) * from;
        const double paid = TURN * std::acos((std::max)(-1.0, (std::min)(1.0, (way.at(0, 0) + way.at(1, 1) + way.at(2, 2) - 1) / 2)));
        search(from, hand::position(from), {0, -finer, finer}, {0, -finer * 0.07, finer * 0.07}, paid);
    }
    out.found = true;
    out.grip = best.grip;
    out.score = best.score;
    out.clasped = best.clasped;
    out.bends = close_on(near, best.grip, left, false);
    return out;
}
