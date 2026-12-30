#include "core/solid.hpp"
#include <algorithm>
#include <cmath>
#include <numeric>

using cam::Vec3;
using hand::minus;
namespace {
Vec3 plus(Vec3 a, Vec3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
Vec3 apply(const cam::Mat4& m, Vec3 p) {
    return {m.at(0, 0) * p.x + m.at(0, 1) * p.y + m.at(0, 2) * p.z + m.at(0, 3), m.at(1, 0) * p.x + m.at(1, 1) * p.y + m.at(1, 2) * p.z + m.at(1, 3),
            m.at(2, 0) * p.x + m.at(2, 1) * p.y + m.at(2, 2) * p.z + m.at(2, 3)};
}
void grow(Vec3& lo, Vec3& hi, Vec3 p) {
    lo = {(std::min)(lo.x, p.x), (std::min)(lo.y, p.y), (std::min)(lo.z, p.z)};
    hi = {(std::max)(hi.x, p.x), (std::max)(hi.y, p.y), (std::max)(hi.z, p.z)};
}
constexpr double FAR = 1e9, STEP = 0.02;
bool apart(Vec3 alo, Vec3 ahi, Vec3 blo, Vec3 bhi) { return alo.x > bhi.x || ahi.x < blo.x || alo.y > bhi.y || ahi.y < blo.y || alo.z > bhi.z || ahi.z < blo.z; }
void bounds(const solid::Triangle& t, Vec3& lo, Vec3& hi) { grow(lo, hi, t.a); grow(lo, hi, t.b); grow(lo, hi, t.c); }
// Boite de rayon r autour de p (repere commun), vue dans le repere d'un modele tourne.
void box_in(const solid::Thing& thing, Vec3 lo, Vec3 hi, Vec3& out_lo, Vec3& out_hi) {
    const Vec3 c = apply(thing.back, cam::scale(plus(lo, hi), 0.5)), h = cam::scale(minus(hi, lo), 0.5);
    const cam::Mat4& b = thing.back;
    const auto reach = [&](int l) { return std::abs(b.at(l, 0)) * h.x + std::abs(b.at(l, 1)) * h.y + std::abs(b.at(l, 2)) * h.z; };
    const Vec3 r{reach(0), reach(1), reach(2)};
    out_lo = minus(c, r);
    out_hi = plus(c, r);
}
// Le segment a -> b traverse-t-il le triangle ? normal : unitaire, du cote de a.
bool crosses(const solid::Triangle& t, Vec3 a, Vec3 b, Vec3& normal, double& beyond) {
    const Vec3 u = minus(t.b, t.a), v = minus(t.c, t.a);
    Vec3 n = cam::cross(u, v);
    const double size = cam::length(n);
    if (size < 1e-12) return false;
    n = cam::scale(n, 1 / size);
    const double da = cam::dot(n, minus(a, t.a)), db = cam::dot(n, minus(b, t.a));
    if ((da > 0) == (db > 0) || std::abs(da - db) < 1e-12) return false;
    const double at = da / (da - db);
    const Vec3 way = minus(b, a), w = minus({a.x + way.x * at, a.y + way.y * at, a.z + way.z * at}, t.a);
    const double uu = cam::dot(u, u), uv = cam::dot(u, v), vv = cam::dot(v, v), wu = cam::dot(w, u), wv = cam::dot(w, v), d = uv * uv - uu * vv;
    const double s = (uv * wv - vv * wu) / d, r = (uv * wu - uu * wv) / d;
    if (s < -1e-6 || r < -1e-6 || s + r > 1 + 1e-6) return false;
    normal = da > 0 ? n : cam::scale(n, -1);
    beyond = std::abs(db);
    return true;
}
}  // namespace

// Ericson, « Real-Time Collision Detection », 5.1.5.
Vec3 solid::closest_on(const Triangle& t, Vec3 p) {
    const Vec3 ab = minus(t.b, t.a), ac = minus(t.c, t.a), ap = minus(p, t.a);
    const double d1 = cam::dot(ab, ap), d2 = cam::dot(ac, ap);
    if (d1 <= 0 && d2 <= 0) return t.a;
    const Vec3 bp = minus(p, t.b);
    const double d3 = cam::dot(ab, bp), d4 = cam::dot(ac, bp);
    if (d3 >= 0 && d4 <= d3) return t.b;
    const double vc = d1 * d4 - d3 * d2;
    if (vc <= 0 && d1 >= 0 && d3 <= 0) return d1 - d3 > 0 ? plus(t.a, cam::scale(ab, d1 / (d1 - d3))) : t.a;
    const Vec3 cp = minus(p, t.c);
    const double d5 = cam::dot(ab, cp), d6 = cam::dot(ac, cp);
    if (d6 >= 0 && d5 <= d6) return t.c;
    const double vb = d5 * d2 - d1 * d6;
    if (vb <= 0 && d2 >= 0 && d6 <= 0) return d2 - d6 > 0 ? plus(t.a, cam::scale(ac, d2 / (d2 - d6))) : t.a;
    const double va = d3 * d6 - d5 * d4;
    if (va <= 0 && d4 - d3 >= 0 && d5 - d6 >= 0) { const double sum = (d4 - d3) + (d5 - d6); return sum > 0 ? plus(t.b, cam::scale(minus(t.c, t.b), (d4 - d3) / sum)) : t.b; }
    const double whole = va + vb + vc;
    if (!(std::abs(whole) > 1e-30)) return t.a;  // triangle plat
    return plus(t.a, plus(cam::scale(ab, vb / whole), cam::scale(ac, vc / whole)));
}

solid::Mesh::Mesh(std::vector<Triangle> triangles) : triangles_(std::move(triangles)), lo_{FAR, FAR, FAR}, hi_{-FAR, -FAR, -FAR} {
    for (const Triangle& t : triangles_) bounds(t, lo_, hi_);
    nodes_.reserve(triangles_.size() / 2 + 1);
    if (!triangles_.empty()) build(0, unsigned(triangles_.size()));
}

unsigned solid::Mesh::build(unsigned first, unsigned count) {
    const unsigned index = unsigned(nodes_.size());
    nodes_.push_back({{FAR, FAR, FAR}, {-FAR, -FAR, -FAR}, first, count, 0});
    Vec3 lo{FAR, FAR, FAR}, hi{-FAR, -FAR, -FAR};
    for (unsigned i = first; i < first + count; ++i) bounds(triangles_[i], lo, hi);
    nodes_[index].lo = lo;
    nodes_[index].hi = hi;
    if (count <= 6) return index;
    const Vec3 size = minus(hi, lo);
    const int axis = size.x >= size.y && size.x >= size.z ? 0 : size.y >= size.z ? 1 : 2;
    const auto middle = [axis](const Triangle& t) { return axis == 0 ? t.a.x + t.b.x + t.c.x : axis == 1 ? t.a.y + t.b.y + t.c.y : t.a.z + t.b.z + t.c.z; };
    const unsigned half = count / 2;
    std::nth_element(triangles_.begin() + first, triangles_.begin() + first + half, triangles_.begin() + first + count, [&](const Triangle& a, const Triangle& b) { return middle(a) < middle(b); });
    build(first, half);
    const unsigned right = build(first + half, count - half);
    nodes_[index].right = right;
    nodes_[index].count = 0;
    return index;
}

void solid::Mesh::near_box(Vec3 lo, Vec3 hi, std::vector<Triangle>& out) const {
    if (nodes_.empty()) return;
    unsigned waiting[64], n = 0;
    waiting[n++] = 0;
    while (n) {
        const unsigned index = waiting[--n];
        const Node& node = nodes_[index];
        if (apart(lo, hi, node.lo, node.hi)) continue;
        if (!node.count) { waiting[n++] = index + 1; waiting[n++] = node.right; continue; }
        for (unsigned i = node.first; i < node.first + node.count; ++i) {
            Vec3 a{FAR, FAR, FAR}, b{-FAR, -FAR, -FAR};
            bounds(triangles_[i], a, b);
            if (!apart(lo, hi, a, b)) out.push_back(triangles_[i]);
        }
    }
}

Vec3 solid::Thing::center() const { return apply(place, cam::scale(plus(mesh->lo(), mesh->hi()), 0.5)); }
double solid::Thing::size() const { const Vec3 s = minus(mesh->hi(), mesh->lo()); return (std::max)(s.x, (std::max)(s.y, s.z)); }

solid::Touch solid::touch(const std::vector<Thing>& around, Vec3 point, double reach) {
    Touch best;
    best.distance = reach;
    std::vector<Triangle> close;
    for (const Thing& thing : around) {
        const Vec3 p = apply(thing.back, point), r{reach, reach, reach};
        close.clear();
        thing.mesh->near_box(minus(p, r), plus(p, r), close);
        for (const Triangle& t : close) {
            const Vec3 q = closest_on(t, p);
            // Un petit objet pose sur une table passe avant la table : 2 cm d'avance.
            const double d = cam::length(minus(q, p)), rank = d - (thing.loose() ? 0.02 : 0);
            if (d >= reach || (best.on && rank >= best.distance - (best.loose ? 0.02 : 0))) continue;
            best.on = true;
            best.distance = d;
            best.point = apply(thing.place, q);
            best.local = q;
            best.thing = &thing;
            Vec3 n = cam::cross(minus(t.b, t.a), minus(t.c, t.a));
            const double size = cam::length(n);
            best.normal = size > 1e-12 ? cam::scale(n, (cam::dot(n, minus(p, q)) < 0 ? -1 : 1) / size) : Vec3{};
            best.loose = thing.loose();
            best.soft = thing.soft;
            best.control = thing.attached && thing.size() < 0.6;
            best.aim = best.loose ? thing.center() : best.point;
            best.key = thing.key;
            best.buffer = thing.buffer;
            best.size = thing.size();
            for (int i = 0; i < 3; ++i) best.at[i] = thing.at[i];
            best.origin = {thing.place.at(0, 3), thing.place.at(1, 3), thing.place.at(2, 3)};
        }
    }
    return best;
}

Vec3 solid::hull_off(const std::vector<Thing>& around, Vec3 from, Vec3 way) {
    constexpr double AHEAD = 0.30, BELOW = 0.30, REACH = 0.34;  // metres : une boule devant la poitrine, un peu au-dessus de l'eau
    const double size = std::hypot(way.x, way.z);
    if (size < 1e-6) return {};
    const Vec3 chest{from.x + way.x / size * AHEAD, from.y - BELOW, from.z + way.z / size * AHEAD};
    const Touch t = touch(around, chest, REACH);
    if (!t.on || t.soft || t.loose) return {};
    const Vec3 off{chest.x - t.point.x, 0, chest.z - t.point.z};
    const double flat = std::hypot(off.x, off.z);
    return flat > 0.02 ? Vec3{off.x / flat, 0, off.z / flat} : Vec3{-way.x / size, 0, -way.z / size};
}

Vec3 solid::along_hull(const std::vector<Thing>& around, Vec3 from, Vec3 way) {
    const Vec3 off = hull_off(around, from, way);
    const double into = -(way.x * off.x + way.z * off.z);
    return into > 0 ? Vec3{way.x + off.x * into, way.y, way.z + off.z * into} : way;
}

std::vector<solid::Wall> solid::walls_around(const std::vector<Thing>& around, Vec3 axis, double low, double high, double reach) {
    constexpr double BAND = 0.13, SAME = 0.94;                         // metres : demi-hauteur d'une tranche ; meme direction, a 20 degres pres
    std::vector<Wall> walls;
    std::vector<Triangle> close;
    for (const Thing& thing : around) {
        if (thing.soft || thing.loose()) continue;
        for (double y = low + BAND; y < high; y += 2 * BAND) {
            const Vec3 p = apply(thing.back, {axis.x, axis.y + y, axis.z}), r{reach, reach, reach};
            close.clear();
            thing.mesh->near_box(minus(p, r), plus(p, r), close);
            for (const Triangle& t : close) {
                const Vec3 q = apply(thing.place, closest_on(t, p));
                const Vec3 off{axis.x - q.x, 0, axis.z - q.z};
                const double away = std::hypot(off.x, off.z);
                // Plancher et plafond n'arretent pas ; un point de la surface au-dela de la tranche appartient a la suivante.
                if (away >= reach || away < 1e-4 || std::abs(q.y - axis.y - y) > BAND) continue;
                const Vec3 to = cam::scale(off, 1 / away);
                Wall* same = nullptr;
                for (Wall& w : walls) if (cam::dot(w.off, to) > SAME) same = &w;
                if (!same) walls.push_back({to, away});
                else if (away < same->away) *same = {to, away};
            }
        }
    }
    return walls;
}

Vec3 solid::beside(const std::vector<Wall>& walls, Vec3 way, double radius) {
    constexpr double BRAKES = 6;                                       // par seconde : a 10 cm d'une paroi, on n'y va plus qu'a 60 cm/s
    for (int i = 0; i < 4; ++i) for (const Wall& w : walls) {          // dans un angle, corriger pour une paroi peut faire entrer dans l'autre
        const double into = -(way.x * w.off.x + way.z * w.off.z), most = (std::max)(0.0, (w.away - radius) * BRAKES);
        if (into > most) way = {way.x + w.off.x * (into - most), way.y, way.z + w.off.z * (into - most)};
    }
    return way;
}

bool solid::floor_under(const std::vector<Thing>& around, Vec3 from, double depth, double& height) {
    const Vec3 to{from.x, from.y - depth, from.z};
    bool any = false;
    std::vector<Triangle> found;
    for (const Thing& thing : around) {
        if (thing.soft) continue;
        Vec3 p, q, n;
        box_in(thing, minus(to, {0.001, 0, 0.001}), plus(from, {0.001, 0, 0.001}), p, q);
        found.clear();
        thing.mesh->near_box(p, q, found);
        for (const Triangle& t : found) {
            const Triangle placed{apply(thing.place, t.a), apply(thing.place, t.b), apply(thing.place, t.c)};
            double beyond = 0;
            if (crosses(placed, from, to, n, beyond) && std::abs(n.y) > 0.3) {  // beyond : de la surface a « to », le long de sa normale
                const double at = to.y + beyond / std::abs(n.y);
                if (!any || at > height) height = at;
                any = true;
            }
        }
    }
    return any;
}

double solid::step_ahead(const std::vector<Thing>& around, Vec3 feet, Vec3 way) {
    constexpr double HIGHEST = 0.80;
    const double size = std::hypot(way.x, way.z);
    double most = 0, height = 0;
    if (size > 1e-6) for (double ahead : {0.20, 0.32, 0.44}) if (floor_under(around, {feet.x + way.x / size * ahead, feet.y + HIGHEST, feet.z + way.z / size * ahead}, HIGHEST, height)) most = (std::max)(most, height - feet.y);
    return most;
}

// Rien de solide entre a et b, ni contre b ?
static bool in_view(const std::vector<solid::Thing>& around, Vec3 a, Vec3 b, double room) {
    Vec3 lo{FAR, FAR, FAR}, hi{-FAR, -FAR, -FAR}, n;
    grow(lo, hi, a);
    grow(lo, hi, b);
    lo = minus(lo, {room, room, room});
    hi = plus(hi, {room, room, room});
    std::vector<solid::Triangle> found;
    for (const solid::Thing& thing : around) {
        if (thing.soft) continue;
        Vec3 p, q;
        box_in(thing, lo, hi, p, q);
        found.clear();
        thing.mesh->near_box(p, q, found);
        for (const solid::Triangle& t : found) {
            const solid::Triangle placed{apply(thing.place, t.a), apply(thing.place, t.b), apply(thing.place, t.c)};
            double beyond = 0;
            if (crosses(placed, a, b, n, beyond) || cam::length(minus(closest_on(placed, b), b)) < room) return false;
        }
    }
    return true;
}

Vec3 solid::Body::solve(const hand::Hand& hand, const std::vector<Thing>& around, bool free, const cam::Vec3* eyes) {
    if (!hand.visible) { forget(); return {}; }
    const Vec3 target = hand::position(hand.grip);
    // Depart : ou la main etait par rapport au decor, meme si nous avons marche ou si le bateau a tourne.
    Vec3 start = target;
    if (known_) {
        std::vector<Vec3> starts;
        for (const Thing& thing : around) for (const Seen& s : last_) if (s.key == thing.key) {
            const Vec3 now = apply(thing.place, apply(s.back, shown_));
            if (cam::length(minus(now, shown_)) < 0.4) starts.push_back(now);
        }
        start = shown_;
        if (!starts.empty()) {
            std::nth_element(starts.begin(), starts.begin() + starts.size() / 2, starts.end(), [&](Vec3 a, Vec3 b) { return cam::length(minus(a, shown_)) < cam::length(minus(b, shown_)); });
            start = starts[starts.size() / 2];
        }
    }
    known_ = true;
    last_.clear();
    for (const Thing& thing : around) last_.push_back({thing.key, thing.back});
    // Passee sous un tableau de bord ou derriere un montant, la main y restait coincee alors que la vraie est devant nous.
    const double way = cam::length(minus(target, start));
    // Au ras d'un objet pose, la vraie n'a jamais 3 cm de libre autour d'elle : bien plus loin que ce qui l'arrete, on la rejoint par un
    // point plus pres des yeux, d'ou elle descend se poser comme d'habitude.
    Vec3 goal = target;
    if (eyes) if (const double far_ = cam::length(minus(*eyes, target)); clear_ > SEEN ? over_ : way > LOST && far_ > 2 * OVER) goal = plus(target, cam::scale(minus(*eyes, target), OVER / far_));
    if (clear_ > SEEN) {
        const Vec3 left = minus(start, goal);
        if (cam::length(left) < 0.02) clear_ = 0;
        else { shown_ = plus(goal, cam::scale(left, 0.75)); blocked_ = false; return offset_ = minus(shown_, target); }
    } else if (eyes && blocked_ && way > STRAY) {
        const bool plain = in_view(around, *eyes, target, 0.03);
        over_ = !plain;
        clear_ = plain || (way > LOST && in_view(around, *eyes, goal, 0.03)) ? clear_ + 1 : 0;
    } else clear_ = 0;
    // Trop loin (suivi perdu, demi-tour) ou main fermee sur un objet : rejoindre la vraie main.
    blocked_ = false;
    if (free || way > 1.2 || around.empty()) {
        // Sans a-coup : l'ecart se resorbe en un dixieme de seconde.
        offset_ = free && way < 1.2 ? cam::scale(offset_, 0.8) : Vec3{};
        shown_ = plus(target, offset_);
        return offset_;
    }
    struct Ball { Vec3 from; double r; } balls[8];
    int count = 0;
    balls[count++] = {{0, 0, 0}, 0.032};
    if (hand.has_joints) for (const auto& [joint, r] : {std::pair{hand::INDEX_TIP, 0.009}, {hand::MIDDLE_TIP, 0.009}, {hand::LITTLE_TIP, 0.008}, {hand::THUMB_TIP, 0.010}, {hand::INDEX_PROXIMAL, 0.014}, {hand::LITTLE_PROXIMAL, 0.013}, {hand::WRIST, 0.024}})
        balls[count++] = {minus(hand::position(hand.joints[joint]), target), r};
    double reach = 0;
    for (int i = 0; i < count; ++i) reach = (std::max)(reach, cam::length(balls[i].from) + balls[i].r);
    // Triangles sur le trajet, une fois pour toutes.
    Vec3 lo{FAR, FAR, FAR}, hi{-FAR, -FAR, -FAR};
    grow(lo, hi, start);
    grow(lo, hi, target);
    const Vec3 margin{reach + 0.03, reach + 0.03, reach + 0.03};
    lo = minus(lo, margin);
    hi = plus(hi, margin);
    std::vector<Triangle> close;
    for (const Thing& thing : around) {
        if (thing.soft) continue;
        Vec3 a, b;
        box_in(thing, lo, hi, a, b);
        const size_t before = close.size();
        thing.mesh->near_box(a, b, close);
        for (size_t i = before; i < close.size(); ++i) close[i] = {apply(thing.place, close[i].a), apply(thing.place, close[i].b), apply(thing.place, close[i].c)};
        if (close.size() > 6000) break;
    }
    if (close.empty()) { shown_ = target; return offset_ = {}; }
    // Avancer par pas plus courts que le rayon de la paume : son centre ne traverse jamais une surface.
    const int steps = (std::max)(1, (std::min)(80, int(std::ceil(way / STEP))));
    Vec3 p = start, sorted_at;
    std::vector<Triangle> within;  // ceux que la main peut toucher sans s'eloigner de plus de SLACK
    constexpr double SLACK = 0.025;
    const auto sort = [&] {
        if (!within.empty() && cam::length(minus(p, sorted_at)) < SLACK) return;
        within.clear();
        sorted_at = p;
        for (const Triangle& t : close) if (cam::length(minus(closest_on(t, p), p)) < reach + SLACK) within.push_back(t);
    };
    for (int s = 0; s < steps; ++s) {
        const Vec3 left = minus(target, p), before = p;
        const double size = cam::length(left);
        if (size > 1e-9) p = plus(p, cam::scale(left, (std::min)(1.0, STEP / size)));  // jamais plus, meme quand un mur nous a retardes
        for (int round = 0; round < 4; ++round) {
            bool moved = false;
            for (int i = 0; i < count; ++i) {
                sort();
                const Vec3 at = plus(p, balls[i].from);
                // Un doigt de l'autre cote du mur que la paume : revenir juste devant.
                double beyond = -1;
                Vec3 normal;
                for (const Triangle& t : within) {
                    Vec3 n;
                    double d = 0;
                    if (i && crosses(t, p, at, n, d) && d > beyond) { beyond = d; normal = n; }
                }
                if (beyond >= 0) { p = plus(p, cam::scale(normal, beyond + balls[i].r)); moved = blocked_ = true; continue; }
                double nearest = balls[i].r;
                Vec3 push;
                for (const Triangle& t : within) {
                    const Vec3 out = minus(at, closest_on(t, at));
                    const double d = cam::length(out);
                    if (d < nearest && d > 1e-7) { nearest = d; push = cam::scale(out, (balls[i].r - d) / d); }
                }
                if (nearest < balls[i].r - 1e-5) { p = plus(p, push); moved = blocked_ = true; }
            }
            if (!moved) break;
        }
        if (blocked_ && cam::length(minus(p, before)) < 5e-5) break;  // arretee : les pas suivants donneraient la meme place
    }
    shown_ = p;
    return offset_ = minus(p, target);
}
