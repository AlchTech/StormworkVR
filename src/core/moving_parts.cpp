#include "core/moving_parts.hpp"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <functional>
#include <iterator>
#include <map>
#include <numeric>
#include <tuple>

using cam::Vec3;
namespace {
const std::string HELM = "component_seat_helm.mesh", DRIVER_SEAT = "component_seat_racing.mesh", SADDLE = "component_seat_saddle.mesh", HANDLE_SEAT = "component_seat_xs_gun.mesh", SPACE_SEAT = "component_space_seat.mesh";
const std::string CRANK_HANDLE = "component_torque_crank_handle.mesh", PUMP = "component_fluid_pump_manual_handle.mesh", VALVE = "component_fluid_valve_on_off_manual_valve.mesh";
const std::string PILOT_SEATS[] = {"component_pilot_seat.mesh", "component_pilot_seat_compact.mesh", "component_pilot_seat_hotas.mesh"};
struct Box {
    Vec3 lo{1e9, 1e9, 1e9}, hi{-1e9, -1e9, -1e9};
    void add(Vec3 p) {
        lo = {(std::min)(lo.x, p.x), (std::min)(lo.y, p.y), (std::min)(lo.z, p.z)};
        hi = {(std::max)(hi.x, p.x), (std::max)(hi.y, p.y), (std::max)(hi.z, p.z)};
    }
    void add(const Box& b) { add(b.lo); add(b.hi); }
    double x() const { return hi.x - lo.x; }
    double y() const { return hi.y - lo.y; }
    Vec3 centre() const { return {(lo.x + hi.x) / 2, (lo.y + hi.y) / 2, (lo.z + hi.z) / 2}; }
};
struct Piece { Box box; std::vector<unsigned> triangles; };

// Suites de triangles consecutifs -> plages d'indices.
std::vector<std::pair<unsigned, unsigned>> ranges_of(std::vector<unsigned> triangles) {
    std::sort(triangles.begin(), triangles.end());
    std::vector<std::pair<unsigned, unsigned>> out;
    for (unsigned t : triangles) {
        if (!out.empty() && out.back().first + out.back().second == t * 3) out.back().second += 3;
        else out.push_back({t * 3, 3});
    }
    return out;
}

// Epaisseur du panneau : les deux plans z qui portent le plus de surface.
bool panel(const std::vector<Vec3>& v, const std::vector<unsigned>& ix, double& back, double& front) {
    std::map<int, double> area;
    for (size_t t = 0; t + 2 < ix.size(); t += 3) {
        const Vec3 &a = v[ix[t]], &b = v[ix[t + 1]], &c = v[ix[t + 2]];
        if (std::abs(a.z - b.z) > 1e-3 || std::abs(a.z - c.z) > 1e-3) continue;
        area[int(std::lround(a.z * 500))] += std::abs((b.x - a.x) * (c.y - a.y) - (c.x - a.x) * (b.y - a.y)) / 2;
    }
    if (area.size() < 2) return false;
    std::vector<std::pair<double, int>> order;
    for (const auto& [z, s] : area) order.push_back({s, z});
    std::sort(order.rbegin(), order.rend());
    back = (std::min)(order[0].second, order[1].second) / 500.0;
    front = (std::max)(order[0].second, order[1].second) / 500.0;
    return order[1].first > 0.3 * order[0].first;
}

// Morceaux relies par leurs sommets confondus : pour chaque sommet, le numero de son morceau.
std::vector<unsigned> connected(const std::vector<Vec3>& v, const std::vector<unsigned>& ix) {
    std::vector<unsigned> root(v.size());
    std::iota(root.begin(), root.end(), 0u);
    const auto find = [&](unsigned a) { while (root[a] != a) a = root[a] = root[root[a]]; return a; };
    std::map<std::tuple<int, int, int>, unsigned> same;
    for (unsigned i = 0; i < v.size(); ++i) {
        const auto key = std::make_tuple(int(std::lround(v[i].x * 1e4)), int(std::lround(v[i].y * 1e4)), int(std::lround(v[i].z * 1e4)));
        const auto [at, fresh] = same.try_emplace(key, i);
        if (!fresh) root[find(i)] = find(at->second);
    }
    for (size_t t = 0; t + 2 < ix.size(); t += 3) { root[find(ix[t])] = find(ix[t + 1]); root[find(ix[t + 1])] = find(ix[t + 2]); }
    for (unsigned i = 0; i < root.size(); ++i) root[i] = find(i);
    return root;
}

// Porte ou trappe de vehicule a charnieres : une roue de 29 cm de chaque cote, avec son moyeu et son repere.
void find_door_wheels(const std::vector<Vec3>& v, const std::vector<unsigned>& ix, std::vector<parts::Part>& out) {
    const std::vector<unsigned> root = connected(v, ix);
    std::map<unsigned, Piece> pieces;
    for (size_t t = 0; t + 2 < ix.size(); t += 3) {
        Piece& piece = pieces[root[ix[t]]];
        for (int k = 0; k < 3; ++k) piece.box.add(v[ix[t + k]]);
        piece.triangles.push_back(unsigned(t / 3));
    }
    const auto deep = [](const Box& b) { return b.hi.z - b.lo.z; };
    for (const auto& [_, wheel] : pieces) {
        const Box& w = wheel.box;
        if (w.x() < 0.2 || w.x() > 0.4 || std::abs(w.x() - w.y()) > 0.02 || deep(w) > 0.08) continue;
        const Vec3 c = w.centre();
        parts::Part part;
        part.kind = parts::KNOB;
        part.normal = {0, 0, c.z > 0.03 ? 1.0 : -1.0};  // la porte est centree la
        part.pivot = part.a = part.b = c;
        part.turn = 1;
        part.half_x = w.x() / 2;
        std::vector<unsigned> triangles;
        for (const auto& [key, piece] : pieces) {
            const Vec3 p = piece.box.centre();
            if (piece.box.x() <= w.x() && piece.box.y() <= w.y() && std::abs(p.x - c.x) < part.half_x && std::abs(p.y - c.y) < part.half_x && std::abs(p.z - c.z) < 0.05) triangles.insert(triangles.end(), piece.triangles.begin(), piece.triangles.end());
        }
        part.ranges = ranges_of(std::move(triangles));
        out.push_back(part);
    }
}

void find_door_parts(const std::vector<Vec3>& v, const std::vector<unsigned>& ix, const Box& whole, std::vector<parts::Part>& out) {
    double back = 0, front = 0;
    if (!panel(v, ix, back, front)) return;
    const std::vector<unsigned> root = connected(v, ix);
    for (const bool outer : {true, false}) {
        std::map<unsigned, Piece> pieces;
        for (size_t t = 0; t + 2 < ix.size(); t += 3) {
            double off = -1;
            Box box;
            for (int k = 0; k < 3; ++k) { const Vec3 p = v[ix[t + k]]; box.add(p); off = (std::max)(off, outer ? p.z - front : back - p.z); }
            // Au-dela de 12 mm : ce qui depasse, sans la plaque.
            if (off < 0.012 || box.lo.y < 0.75 || box.hi.y > 1.7) continue;
            Piece& piece = pieces[root[ix[t]]];
            piece.box.add(box);
            piece.triangles.push_back(unsigned(t / 3));
        }
        if (pieces.empty()) continue;
        parts::Part part;
        part.normal = {0, 0, outer ? 1.0 : -1.0};
        const Piece* lever = nullptr;
        Piece all;
        for (const auto& [_, piece] : pieces) {
            all.box.add(piece.box);
            all.triangles.insert(all.triangles.end(), piece.triangles.begin(), piece.triangles.end());
            if (piece.box.x() > 0.09 && piece.box.x() < 0.25 && piece.box.x() > 2 * piece.box.y()) lever = &piece;
        }
        if (lever) {
            const Box& b = lever->box;
            const bool right = whole.hi.x - b.hi.x < b.lo.x - whole.lo.x;  // l'axe est du cote du bord
            const Vec3 c = b.centre();
            const double inset = (std::min)(0.015, b.y() / 2);
            part.kind = parts::LEVER;
            part.pivot = {right ? b.hi.x - inset : b.lo.x + inset, c.y, c.z};
            part.a = part.pivot;
            part.b = {right ? b.lo.x : b.hi.x, c.y, c.z};
            part.turn = right ? 1 : -1;
            part.ranges = ranges_of(lever->triangles);
        } else if (all.box.x() < 0.36 && all.box.y() < 0.36 && all.box.x() < 1.6 * all.box.y() && all.box.y() < 1.6 * all.box.x()) {
            part.kind = parts::KNOB;
            part.pivot = part.a = part.b = all.box.centre();
            part.turn = 1;
            part.half_x = (std::max)(all.box.x(), all.box.y()) / 2;
            part.ranges = ranges_of(all.triangles);
        } else if (all.box.x() < 0.36 && all.box.y() > 0.2 && all.box.y() < 0.7) {
            const Vec3 c = all.box.centre();
            part.a = {c.x, all.box.lo.y, c.z};
            part.b = {c.x, all.box.hi.y, c.z};
        } else continue;
        out.push_back(part);
    }
}

void find_button(const std::string& name, const Box& box, unsigned index_count, std::vector<parts::Part>& out) {
    parts::Part part;
    const Vec3 c = box.centre();
    part.kind = parts::BUTTON;
    part.half_x = box.x() / 2;
    part.half_z = (box.hi.z - box.lo.z) / 2;
    part.travel = 0.012;
    part.ranges = {{0, index_count}};
    part.normal = {0, 1, 0};
    part.a = part.b = part.pivot = {c.x, box.hi.y, c.z};
    if (name.find("key_dynamic1") != std::string::npos) {  // la cle elle-meme : on la prend et on la tourne
        part.kind = parts::KEY;
        part.turn = 1;
        part.a = {c.x, box.lo.y + 0.05, c.z};
        out.push_back(part);
        return;
    }
    out.push_back(part);
    if (name.find("2_side") != std::string::npos) {
        part.normal = {0, -1, 0};
        part.a = part.b = part.pivot = {c.x, box.lo.y, c.z};
        out.push_back(part);
    }
}
}  // namespace

namespace {
bool item(const std::string& name) { return name.rfind("equipment_", 0) == 0 || name.rfind("component_inventory_equipment_", 0) == 0; }
void find_whole(parts::Kind kind, const Box& box, unsigned index_count, std::vector<parts::Part>& out) {
    parts::Part part;
    if (kind == parts::SLIDER) part.ranges = {{0, index_count}};
    part.kind = kind;
    part.normal = {0, 1, 0};
    const Vec3 c = box.centre();
    part.a = part.b = part.pivot = c;
    const double x = box.x(), y = box.y(), z = box.hi.z - box.lo.z;
    if (kind == parts::SLIDER) { part.a = {c.x, box.hi.y - 0.025, box.lo.z}; part.b = {c.x, box.hi.y - 0.025, box.hi.z}; }
    else if (x >= y && x >= z) { part.a.x = box.lo.x; part.b.x = box.hi.x; }
    else if (y >= z) { part.a.y = box.lo.y; part.b.y = box.hi.y; }
    else { part.a.z = box.lo.z; part.b.z = box.hi.z; }
    out.push_back(part);
}
}  // namespace

// Tout tourne autour de z, sauf la plaque du fond ; la jante est la partie la plus large.
static void find_wheel(const std::vector<Vec3>& v, std::vector<parts::Part>& out) {
    parts::Part part;
    part.kind = parts::WHEEL;
    part.turn = 1;
    double front = 0;
    for (const Vec3& p : v) front = (std::min)(front, p.z);
    double rim_z = 0, radius = 0;
    int rim = 0;
    for (const Vec3& p : v) if (p.z < front + 0.06) { const double d = std::hypot(p.x, p.y); if (d > 0.27) { rim_z += p.z; radius += d; ++rim; } }
    if (!rim) return;
    part.half_x = radius / rim;
    part.pivot = {0, 0, rim_z / rim};
    part.a = part.b = part.pivot;
    part.normal = {0, 0, -1};
    part.look = {0, 0, (std::max)(-0.06, (std::min)(0.06, part.pivot.z))};  // le moyeu, dans sa case
    part.eyes = {0, 0.55, -0.58};  // mesure en jeu
    for (const Vec3& p : v) part.moving.push_back(p.z < -0.1445);
    out.push_back(part);
}

// ---------- Sieges de pilotage ----------
// Leur modele est decrit assis, regard vers z, haut vers y. Chaque sommet est un coin de triangle.
namespace {
struct Shape { std::vector<unsigned> root; std::map<unsigned, Piece> pieces; };
Shape shape_of(const std::vector<Vec3>& v) {
    std::vector<unsigned> ix(v.size());
    std::iota(ix.begin(), ix.end(), 0u);
    Shape shape{connected(v, ix), {}};
    for (unsigned i = 0; i < v.size(); ++i) shape.pieces[shape.root[i]].box.add(v[i]);
    return shape;
}
Vec3 average(const std::vector<Vec3>& v, const std::function<bool(size_t)>& kept) {
    Vec3 sum;
    int n = 0;
    for (size_t i = 0; i < v.size(); ++i) if (kept(i)) { sum = {sum.x + v[i].x, sum.y + v[i].y, sum.z + v[i].z}; ++n; }
    return cam::scale(sum, 1.0 / (std::max)(1, n));
}
// Decrit le modele depuis cet axe : z s'eloigne du pilote le long de la colonne, le milieu est a l'origine. Tout ce qui sait tenir une
// barre de bateau sait alors tenir ce volant.
void stand_on(Vec3 middle, double lean, std::vector<Vec3>& v, std::vector<unsigned char>& raw, parts::Part& part) {
    const double c = std::cos(lean), s = std::sin(lean);
    const auto put = [&](Vec3 p) { p = {p.x - middle.x, p.y - middle.y, p.z - middle.z}; return Vec3{p.x, c * p.y + s * p.z, c * p.z - s * p.y}; };
    for (size_t i = 0; i < v.size(); ++i) {
        v[i] = put(v[i]);
        const float p[3] = {float(v[i].x), float(v[i].y), float(v[i].z)};
        std::memcpy(&raw[i * parts::VERTEX_BYTES], p, sizeof(p));
    }
    part.look = put({});
    part.eyes = put(part.eyes);
    for (Vec3& p : part.firm) p = put(p);
}
void find_driver_wheel(std::vector<Vec3>& v, std::vector<unsigned char>& raw, std::vector<parts::Part>& out) {
    const Shape shape = shape_of(v);
    unsigned rim = 0;
    const Box* ring = nullptr;
    for (const auto& [root, piece] : shape.pieces) if (piece.box.x() > 0.35 && piece.box.x() < 0.55 && piece.box.y() > 0.30 && piece.box.y() < 0.55 && piece.box.hi.z - piece.box.lo.z < 0.25 && piece.box.lo.z > 0.1) { rim = root; ring = &piece.box; }
    if (!ring) return;
    const auto on_rim = [&](size_t i) { return shape.root[i] == rim; };
    const Vec3 top = average(v, [&](size_t i) { return on_rim(i) && v[i].y > ring->hi.y - 0.05; }), low = average(v, [&](size_t i) { return on_rim(i) && v[i].y < ring->lo.y + 0.05; });
    parts::Part part;
    part.kind = parts::WHEEL;
    part.turn = 1;
    part.normal = {0, 0, -1};
    part.roams = true;
    part.firm = {{0, 0.72, -0.28}, {0, 0.28, 0.55}};  // seat_racing.xml : cases (0, 3, -1) et (0, 1, 2) ; plus haut, le jeu ne repond plus
    part.eyes = {0, 0.98, 0.03};
    const Vec3 middle{0, (top.y + low.y) / 2, (top.z + low.z) / 2};
    stand_on(middle, std::atan2(top.z - low.z, top.y - low.y), v, raw, part);
    double radius = 0;
    int n = 0;
    for (size_t i = 0; i < v.size(); ++i) if (on_rim(i)) { radius += std::hypot(v[i].x, v[i].y); ++n; }
    part.half_x = radius / n;
    // Tournent avec la jante : les branches et le moyeu, qui ne s'ecartent pas de l'axe.
    std::map<unsigned, Box> now;
    for (size_t i = 0; i < v.size(); ++i) now[shape.root[i]].add(v[i]);
    for (size_t i = 0; i < v.size(); ++i) {
        const Box& b = now[shape.root[i]];
        part.moving.push_back(b.lo.z > -0.06 && b.hi.z < 0.13 && b.x() < 0.5 && b.y() < 0.5 && std::abs(b.centre().x) < 0.2 && std::abs(b.centre().y) < 0.2);
    }
    out.push_back(part);
}
void find_handlebar(std::vector<Vec3>& v, std::vector<unsigned char>& raw, std::vector<parts::Part>& out) {
    const Shape shape = shape_of(v);
    unsigned bar = 0;
    const Box* whole = nullptr;
    for (const auto& [root, piece] : shape.pieces) if (piece.box.x() > 0.6 && piece.box.lo.y > 0.05) { bar = root; whole = &piece.box; }
    if (!whole) return;
    parts::Part part;
    part.kind = parts::WHEEL;
    part.turn = 1;
    part.normal = {0, 0, -1};
    part.roams = true;
    part.full = 0.55;
    part.most = 0.65;
    part.eyes = {0, 0.75, 0.21};
    stand_on({0, whole->lo.y + 0.04, whole->hi.z - 0.03}, 65 / 57.29578, v, raw, part);  // colonne couchee vers le pilote, comme sur une moto
    for (size_t i = 0; i < v.size(); ++i) part.moving.push_back(shape.root[i] == bar);
    for (const double side : {-1.0, 1.0}) {
        const auto far_out = [&](double from, double to) { return average(v, [&, from, to](size_t i) { return part.moving[i] && v[i].x * side > from && v[i].x * side < to; }); };
        part.grips.push_back({far_out(0.24, 0.29), far_out(0.33, 0.40)});
    }
    part.a = part.grips[0].first;
    part.b = part.grips[0].second;
    part.half_x = 0.30;
    out.push_back(part);
}
// Manche entre les jambes, ou petits manches au bout des accoudoirs. Un morceau etroit, assez haut, devant le siege.
void find_sticks(const std::string& name, const std::vector<Vec3>& v, std::vector<parts::Part>& out) {
    const Shape shape = shape_of(v);
    const bool space = name == SPACE_SEAT;
    for (const double side : space ? std::vector<double>{-1, 1} : std::vector<double>{0}) {
        parts::Part part;
        part.kind = parts::STICK;
        part.turn = 1;
        part.normal = {0, 1, 0};
        part.roams = true;
        part.eyes = space ? Vec3{0, 0.30, 0.15} : Vec3{0, 0.98, 0.03};
        std::map<unsigned, bool> mine;
        const Box* top = nullptr;
        Box all;
        for (const auto& [root, piece] : shape.pieces) {
            const Box& b = piece.box;
            const Vec3 c = b.centre();
            const bool narrow = b.x() < 0.04 && b.y() > 0.05, here = space ? std::abs(c.x - side * 0.335) < 0.03 && b.lo.z > 0.30 && b.y() < 0.10 : std::abs(c.x) < 0.01 && c.z > 0.15;
            if (!narrow || !here) continue;
            mine[root] = true;
            all.add(b);
            if (!top || b.hi.y > top->hi.y) top = &b;
        }
        if (!top) continue;
        const Vec3 c = top->centre();
        part.a = {c.x, top->lo.y, space ? top->lo.z + 0.01 : c.z};
        part.b = {c.x, top->hi.y, space ? top->hi.z - 0.01 : c.z};
        // Son pied : la ou il sort de la planche.
        const Vec3 foot = average(v, [&](size_t i) { return mine.count(shape.root[i]) && v[i].y < all.lo.y + 0.03; });
        part.pivot = {c.x, all.lo.y, foot.z};
        for (size_t i = 0; i < v.size(); ++i) part.moving.push_back(mine.count(shape.root[i]) != 0);
        // Le palonnier et les gaz sous la main gauche. Le monde du jeu est en miroir : la gauche du pilote est vers -x.
        part.second = space && side < 0;
        out.push_back(part);
    }
}
// Boitier a deux poignees verticales : il ne bouge pas de lui-meme, c'est ce qu'il commande qui tourne.
void find_handles(const std::vector<Vec3>& v, std::vector<parts::Part>& out) {
    Box whole;
    for (const Vec3& p : v) whole.add(p);
    for (const double side : {-1.0, 1.0}) {
        parts::Part part;
        part.kind = parts::STICK;
        part.normal = {0, 1, 0};
        part.roams = true;
        part.eyes = {0, 0.36, -0.33};
        part.a = {side * 0.10, whole.lo.y + 0.04, whole.lo.z + 0.03};
        part.b = {side * 0.10, whole.hi.y - 0.03, whole.lo.z + 0.03};
        part.pivot = {side * 0.10, whole.lo.y - 0.25, whole.lo.z + 0.03};
        part.moving.assign(v.size(), false);
        out.push_back(part);
    }
}
bool station(const std::string& name) { return name == HELM || name == DRIVER_SEAT || name == SADDLE || name == HANDLE_SEAT || name == SPACE_SEAT || std::find(std::begin(PILOT_SEATS), std::end(PILOT_SEATS), name) != std::end(PILOT_SEATS); }
}  // namespace

std::pair<Vec3, Vec3> parts::Part::bar(Vec3 p) const {
    std::pair<Vec3, Vec3> best{a, b};
    double nearest = 1e9;
    for (const auto& grip : grips) {
        const Vec3 c{(grip.first.x + grip.second.x) / 2 - p.x, (grip.first.y + grip.second.y) / 2 - p.y, (grip.first.z + grip.second.z) / 2 - p.z};
        if (const double d = cam::length(c); d < nearest) { nearest = d; best = grip; }
    }
    return best;
}

// Manivelle ou bras de pompe : sa poignee est le bout le plus loin de l'axe.
static void find_crank(const std::string& name, const std::vector<Vec3>& v, const Box& whole, std::vector<parts::Part>& out) {
    parts::Part part;
    part.kind = parts::CRANK;
    part.normal = {0, 1, 0};
    const bool pump = name == PUMP;
    Box grip;
    for (const Vec3& p : v) if (pump ? p.y < whole.lo.y + 0.15 : p.y > whole.hi.y - 0.07) grip.add(p);
    const Vec3 c = grip.centre();
    part.a = {c.x, pump ? grip.lo.y : whole.hi.y - 0.07, c.z};
    part.b = {c.x, grip.hi.y, c.z};
    part.look = {0, pump ? 0 : 0.05, 0};
    out.push_back(part);
}

Vec3 parts::Part::nearest(Vec3 p) const {
    if (kind == PANEL) return {(std::max)(a.x, (std::min)(b.x, p.x)), (std::max)(a.y, (std::min)(b.y, p.y)), (std::max)(a.z, (std::min)(b.z, p.z))};
    if (rim()) {
        const double x = p.x - pivot.x, y = p.y - pivot.y, d = (std::max)(1e-6, std::hypot(x, y));
        return {pivot.x + x / d * half_x, pivot.y + y / d * half_x, pivot.z};
    }
    const auto [from, to] = bar(p);
    const Vec3 way{to.x - from.x, to.y - from.y, to.z - from.z};
    const double size = cam::dot(way, way), t = size > 1e-9 ? (std::max)(0.0, (std::min)(1.0, ((p.x - from.x) * way.x + (p.y - from.y) * way.y + (p.z - from.z) * way.z) / size)) : 0;
    return {from.x + way.x * t, from.y + way.y * t, from.z + way.z * t};
}

bool parts::useful(const std::string& name) {
    return name.find("door") != std::string::npos || name.find("button") != std::string::npos || name.find("throttle_lever_dynamic") != std::string::npos || station(name) || item(name) || name == SMALL_RACK || name == LARGE_RACK || name == CRANK_HANDLE || name == PUMP || name == VALVE;
}

bool parts::read(const std::string& name, const std::vector<unsigned char>& file, Model& out) {
    const bool door = name.find("door") != std::string::npos;
    const bool button = name.find("button") != std::string::npos && name.find("dynamic") != std::string::npos && name != "component_button_flip_dynamic1.mesh" && name != "component_button_key_dynamic2.mesh";
    const bool slider = name.find("throttle_lever_dynamic") != std::string::npos;
    const bool rack = name == SMALL_RACK || name == LARGE_RACK, seat = station(name) || rack, crank = name == CRANK_HANDLE || name == PUMP, valve = name == VALVE, slides = name.rfind("component_door_manual_slide", 0) == 0 && name.find("dynamic") != std::string::npos;
    if ((!door && !button && !slider && !seat && !crank && !valve && !item(name)) || file.size() < 18 || std::memcmp(file.data(), "mesh", 4)) return false;
    unsigned short count = 0;
    std::memcpy(&count, &file[8], 2);
    const size_t end = 14 + size_t(count) * VERTEX_BYTES;
    if (end + 4 > file.size()) return false;
    unsigned indices = 0;
    std::memcpy(&indices, &file[end], 4);
    if (!indices || indices % 3 || indices > 100000 || end + 4 + size_t(indices) * 2 > file.size()) return false;
    out = {};
    out.name = name;
    out.vertex_count = count;
    out.index_count = indices;
    out.vertices.assign(file.begin() + 14, file.begin() + end);
    std::vector<Vec3> v(count);
    Box whole;
    for (unsigned i = 0; i < count; ++i) {
        float p[3];
        std::memcpy(p, &file[14 + size_t(i) * VERTEX_BYTES], sizeof(p));
        v[i] = {p[0], p[1], p[2]};
        whole.add(v[i]);
    }
    std::vector<unsigned> ix(indices);
    for (unsigned i = 0; i < indices; ++i) {
        unsigned short k = 0;
        std::memcpy(&k, &file[end + 4 + size_t(i) * 2], 2);
        if (k >= count) return false;
        ix[i] = k;
    }
    out.lo = whole.lo;
    out.hi = whole.hi;
    if (seat) {  // fondu dans son vehicule : un sommet par coin de triangle, dans l'ordre des triangles
        std::vector<Vec3> corners(indices);
        std::vector<unsigned char> raw(size_t(indices) * VERTEX_BYTES);
        for (unsigned i = 0; i < indices; ++i) { corners[i] = v[ix[i]]; std::memcpy(&raw[size_t(i) * VERTEX_BYTES], &out.vertices[size_t(ix[i]) * VERTEX_BYTES], VERTEX_BYTES); }
        v = std::move(corners);
        out.vertices = std::move(raw);
        out.vertex_count = indices;
    }
    const bool vehicle = name.rfind("component_door_manual", 0) == 0;
    out.carried = name.rfind("equipment_handitem_", 0) == 0;
    if (name.rfind("equipment_", 0) == 0) {
        out.kind = name.substr(out.carried ? 19 : 10);
        out.kind.resize(out.kind.size() - 5);  // « .mesh »
        // Le verre du viseur de la mitraillette est peint, plein : on ne verrait pas la cible au travers.
        const auto glass = [&](unsigned i) { static const unsigned char tint[3] = {160, 160, 199}; return !std::memcmp(&out.vertices[size_t(i) * VERTEX_BYTES + 12], tint, 3); };
        for (size_t t = 0; t + 2 < ix.size(); t += 3) {
            if (glass(ix[t]) && glass(ix[t + 1]) && glass(ix[t + 2])) { out.opened = true; continue; }
            for (size_t k = t; k < t + 3; ++k) { out.corners.push_back(v[ix[k]]); out.order.push_back(static_cast<unsigned short>(ix[k])); }
        }
    }
    if (slider) find_whole(SLIDER, whole, indices, out.parts);
    else if (name == HELM) find_wheel(v, out.parts);
    else if (name == DRIVER_SEAT) find_driver_wheel(v, out.vertices, out.parts);
    else if (name == SADDLE) find_handlebar(v, out.vertices, out.parts);
    else if (name == HANDLE_SEAT) find_handles(v, out.parts);
    else if (rack) {  // l'objet se pose au milieu, sur le dessus
        find_whole(RACK, whole, indices, out.parts);
        Part& part = out.parts[0];
        part.a = part.b = part.pivot = {(whole.lo.x + whole.hi.x) / 2, 0.03, (whole.lo.z + whole.hi.z) / 2};
    }
    else if (seat) find_sticks(name, v, out.parts);
    else if (item(name)) find_whole(ITEM, whole, indices, out.parts);
    else if (crank) find_crank(name, v, whole, out.parts);
    else if (valve) find_whole(PULL, whole, indices, out.parts);
    else if (slides) { find_whole(PANEL, whole, indices, out.parts); out.parts[0].a = whole.lo; out.parts[0].b = whole.hi; }
    else if (button) find_button(name, whole, indices, out.parts);
    else if (vehicle) find_door_wheels(v, ix, out.parts);
    else if (whole.x() > 0.6 && whole.x() < 2 && whole.y() > 1.7 && whole.y() < 2.6 && whole.hi.z - whole.lo.z < 0.6) find_door_parts(v, ix, whole, out.parts);
    return !out.parts.empty();
}

bool parts::placed(const Model& model, const unsigned char* memory, cam::Mat4& place) {
    const auto at = [](const unsigned char* raw, size_t i) { float p[3]; std::memcpy(p, raw + i * VERTEX_BYTES, sizeof(p)); return Vec3{p[0], p[1], p[2]}; };
    const auto minus = [](Vec3 a, Vec3 b) { return Vec3{a.x - b.x, a.y - b.y, a.z - b.z}; };
    const unsigned char* file = model.vertices.data();
    const size_t count = model.vertex_count;
    // Trois sommets bien ecartes, pour un repere precis.
    const Vec3 a = at(file, 0);
    size_t second = 0, third = 0;
    double best = 0;
    for (size_t i = 1; i < count; ++i) if (const double d = cam::length(minus(at(file, i), a)); d > best) { best = d; second = i; }
    if (best < 1e-3) return false;
    const Vec3 along = minus(at(file, second), a);
    best = 0;
    for (size_t i = 1; i < count; ++i) if (const double d = cam::length(cam::cross(along, minus(at(file, i), a))); d > best) { best = d; third = i; }
    if (best < 1e-6) return false;
    const auto frame = [&](const unsigned char* raw) {
        const Vec3 u = minus(at(raw, second), at(raw, 0)), w = minus(at(raw, third), at(raw, 0));
        const Vec3 x = cam::scale(u, 1 / (std::max)(1e-9, cam::length(u))), n = cam::cross(x, w), z = cam::scale(n, 1 / (std::max)(1e-9, cam::length(n))), y = cam::cross(z, x);
        cam::Mat4 m;
        const Vec3 columns[3] = {x, y, z};
        for (int c = 0; c < 3; ++c) { m.at(0, c) = columns[c].x; m.at(1, c) = columns[c].y; m.at(2, c) = columns[c].z; }
        return m;
    };
    for (double hand : {1.0, -1.0}) {  // -1 : piece posee en miroir
        cam::Mat4 turn = frame(memory);
        if (hand < 0) for (int l = 0; l < 3; ++l) turn.at(l, 2) *= -1;
        turn = turn * cam::rigid_inverse(frame(file));
        const Vec3 b = at(memory, 0);
        turn.at(0, 3) = b.x - (turn.at(0, 0) * a.x + turn.at(0, 1) * a.y + turn.at(0, 2) * a.z);
        turn.at(1, 3) = b.y - (turn.at(1, 0) * a.x + turn.at(1, 1) * a.y + turn.at(1, 2) * a.z);
        turn.at(2, 3) = b.z - (turn.at(2, 0) * a.x + turn.at(2, 1) * a.y + turn.at(2, 2) * a.z);
        bool same = true;
        for (size_t i = 0; same && i < count; ++i) {
            const Vec3 p = at(file, i), q = at(memory, i);
            const Vec3 moved{turn.at(0, 0) * p.x + turn.at(0, 1) * p.y + turn.at(0, 2) * p.z + turn.at(0, 3), turn.at(1, 0) * p.x + turn.at(1, 1) * p.y + turn.at(1, 2) * p.z + turn.at(1, 3),
                             turn.at(2, 0) * p.x + turn.at(2, 1) * p.y + turn.at(2, 2) * p.z + turn.at(2, 3)};
            same = cam::length(minus(moved, q)) < 1e-3;
        }
        if (same) { place = turn; return true; }
    }
    return false;
}

double parts::apart(const Model& model, const cam::Mat4& place, cam::Vec3 point) {
    const Vec3 d{point.x - place.at(0, 3), point.y - place.at(1, 3), point.z - place.at(2, 3)};
    double sum = 0;
    for (int c = 0; c < 3; ++c) {
        const double at = d.x * place.at(0, c) + d.y * place.at(1, c) + d.z * place.at(2, c);
        const double lo = c == 0 ? model.lo.x : c == 1 ? model.lo.y : model.lo.z, hi = c == 0 ? model.hi.x : c == 1 ? model.hi.y : model.hi.z;
        const double out = (std::max)(0.0, (std::max)(lo - at, at - hi));
        sum += out * out;
    }
    return std::sqrt(sum);
}

cam::Mat4 parts::carried_place(const cam::Mat4& grip, const cam::Mat4& pointing, const Model& item, const Hold& hold, bool left, const Fit& fit) {
    const cam::Mat4 aim = pointing * cam::pose(std::sin(fit.pitch / 2), 0, 0, std::cos(fit.pitch / 2), {});
    const cam::Vec3 right = cam::scale(cam::cross(hold.ahead, hold.up), -1);  // le monde du jeu est en miroir
    cam::Vec3 palm = hold.palm;
    if (hold.centred) palm.y = (item.lo.y + item.hi.y) / 2;
    const double side = left ? -hold.side : hold.side;
    palm = {palm.x + side * right.x, palm.y + side * right.y, palm.z + side * right.z};
    cam::Mat4 m;
    for (int l = 0; l < 3; ++l) {
        m.at(l, 0) = aim.at(l, 0) * right.x + aim.at(l, 1) * hold.up.x - aim.at(l, 2) * hold.ahead.x;
        m.at(l, 1) = aim.at(l, 0) * right.y + aim.at(l, 1) * hold.up.y - aim.at(l, 2) * hold.ahead.y;
        m.at(l, 2) = aim.at(l, 0) * right.z + aim.at(l, 1) * hold.up.z - aim.at(l, 2) * hold.ahead.z;
        m.at(l, 3) = grip.at(l, 3) - m.at(l, 0) * palm.x - m.at(l, 1) * palm.y - m.at(l, 2) * palm.z - fit.forward * aim.at(l, 2) + fit.up * aim.at(l, 1) + fit.right * aim.at(l, 0);
    }
    return m;
}

cam::Mat4 parts::motion(const Part& part, double value, double side) {
    cam::Mat4 m;
    if (part.kind == STICK) {
        const double forth = part.turn * value / 2, aside = part.turn * side / 2;
        const auto at = [](Vec3 p, double k) { return cam::pose(0, 0, 0, 1, cam::scale(p, k)); };
        return at(part.pivot, 1) * cam::pose(std::sin(forth), 0, 0, std::cos(forth), {}) * cam::pose(0, 0, -std::sin(aside), std::cos(aside), {}) * at(part.pivot, -1);
    }
    if (part.kind == SLIDER) { m.at(0, 3) = value; return m; }
    if (part.kind == BUTTON) {
        m.at(0, 3) = -part.normal.x * value; m.at(1, 3) = -part.normal.y * value; m.at(2, 3) = -part.normal.z * value;
        return m;
    }
    const double c = std::cos(part.turn * value), s = std::sin(part.turn * value);
    if (part.kind == KEY) {
        m.at(0, 0) = c; m.at(0, 2) = s; m.at(2, 0) = -s; m.at(2, 2) = c;
        m.at(0, 3) = part.pivot.x - c * part.pivot.x - s * part.pivot.z;
        m.at(2, 3) = part.pivot.z + s * part.pivot.x - c * part.pivot.z;
        return m;
    }
    m.at(0, 0) = c; m.at(0, 1) = -s; m.at(1, 0) = s; m.at(1, 1) = c;
    m.at(0, 3) = part.pivot.x - c * part.pivot.x + s * part.pivot.y;
    m.at(1, 3) = part.pivot.y - s * part.pivot.x - c * part.pivot.y;
    return m;
}
