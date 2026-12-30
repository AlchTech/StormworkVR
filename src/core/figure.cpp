#include "core/figure.hpp"
#include "core/limb.hpp"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <map>

using namespace limb;
namespace {
constexpr double PI = 3.14159265358979;
using figure::Cloth;
enum { HEAD_BONE = figure::BONES - 1 };
constexpr int arm_bone(int side) { return figure::TRUNK + side * figure::ARM; }                                // side : 0 gauche, 1 droite, comme les mains
constexpr int leg_bone(int side) { return figure::TRUNK + 2 * figure::ARM + side * (figure::LEG + 2); }

// Un anneau : son os, sa place le long de l'axe (pour les normales), demi-largeur, devant, derriere, et de combien il est carre (2 : ellipse).
struct Ring { int bone; double along, wide, front, back, square = 2, y = 0; };
double power(double c, double n) { return std::copysign(std::pow(std::abs(c), 2 / n), c); }
Vec3 rim(const Ring& r, double angle) {  // 0 : devant ; un quart de tour : a droite
    const double s = std::sin(angle), c = std::cos(angle);
    return {r.wide * power(s, r.square), r.y, -(c > 0 ? r.front : r.back) * power(c, r.square)};
}

struct Tailor {
    figure::Skin skin;
    const figure::Colours& dye;
    unsigned corner(int bone, Vec3 at, Vec3 normal, Cloth cloth) {
        const float raw[13] = {float(at.x), float(at.y), float(at.z), 0, 0, 0, float(normal.x), float(normal.y), float(normal.z), float(bone), float(bone), 1, 0};
        const auto* b = reinterpret_cast<const unsigned char*>(raw);
        skin.vertices.insert(skin.vertices.end(), b, b + avatar::VERTEX_BYTES);
        std::memcpy(&skin.vertices[skin.vertices.size() - avatar::VERTEX_BYTES + 12], dye[size_t(cloth)].data(), 4);
        return unsigned(skin.vertices.size() / avatar::VERTEX_BYTES - 1);
    }
    void face(unsigned a, unsigned b, unsigned c) { for (unsigned i : {a, b, c}) skin.indices.push_back(i); }
    // Une peau tendue sur des anneaux, du haut vers le bas, a facettes comme les personnages du jeu : une normale par face. Fermee aux bouts si
    // on le demande.
    void loft(const std::vector<Ring>& rings, int sides, Cloth cloth, bool top = false, bool bottom = false) {
        const auto at = [&](size_t i, int k) { return rim(rings[i], 2 * PI * (k + 0.5) / sides); };
        const auto laid = [&](size_t i, int k) { Vec3 p = at(i, k); p.y = rings[i].along; return p; };
        for (size_t i = 0; i + 1 < rings.size(); ++i) for (int k = 0; k < sides; ++k) {
            const Vec3 out = unit(cam::cross(sub(laid(i, k + 1), laid(i + 1, k)), sub(laid(i + 1, k + 1), laid(i, k))));
            const unsigned a_ = corner(rings[i].bone, at(i, k), out, cloth), b_ = corner(rings[i].bone, at(i, k + 1), out, cloth), c_ = corner(rings[i + 1].bone, at(i + 1, k), out, cloth), d_ = corner(rings[i + 1].bone, at(i + 1, k + 1), out, cloth);
            face(a_, b_, c_);
            face(b_, d_, c_);
        }
        for (const bool end : {false, true}) if (end ? bottom : top) {
            const size_t i = end ? rings.size() - 1 : 0;
            const unsigned middle = corner(rings[i].bone, {0, rings[i].y, (rings[i].back - rings[i].front) / 2}, {0, end ? -1.0 : 1.0, 0}, cloth);
            for (int k = 0; k < sides; ++k) {
                const unsigned a = corner(rings[i].bone, at(i, k), {0, end ? -1.0 : 1.0, 0}, cloth), b = corner(rings[i].bone, at(i, k + 1), {0, end ? -1.0 : 1.0, 0}, cloth);
                if (end) face(middle, a, b); else face(middle, b, a);
            }
        }
    }
    // Un pave aux aretes vives, tenu par un seul os.
    void box(int bone, Vec3 at, Vec3 x, Vec3 y, Vec3 z, Cloth cloth) {
        const Vec3 axes[3] = {x, y, z};
        for (int a = 0; a < 3; ++a) for (const double side : {-1.0, 1.0}) {
            const Vec3 u = axes[(a + 1) % 3], v = axes[(a + 2) % 3], out = cam::scale(axes[a], side), n = unit(out), middle = add(at, out);
            unsigned c[4];
            int k = 0;
            for (const auto& [p, q] : {std::pair{-1.0, -1.0}, {1.0, -1.0}, {1.0, 1.0}, {-1.0, 1.0}}) c[k++] = corner(bone, add(add(middle, cam::scale(u, p)), cam::scale(v, q)), n, cloth);
            const bool turns = cam::dot(cam::cross(u, v), n) > 0;
            face(c[0], c[turns ? 1 : 2], c[turns ? 2 : 1]);
            face(c[0], c[turns ? 2 : 3], c[turns ? 3 : 2]);
        }
    }
    // Une sangle posee sur une peau : a chaque point, son os, sa place, le dehors, et sa demi-largeur.
    struct Loop { int bone; Vec3 at, out, half; };
    void strap(const std::vector<Loop>& loops, double thick, Cloth cloth) {
        std::vector<std::array<unsigned, 6>> rows;
        for (const Loop& l : loops) {
            const Vec3 up = cam::scale(unit(l.out), thick), way = unit(l.half);
            rows.push_back({corner(l.bone, sub(l.at, l.half), cam::scale(way, -1), cloth), corner(l.bone, add(sub(l.at, l.half), up), cam::scale(way, -1), cloth), corner(l.bone, add(sub(l.at, l.half), up), unit(l.out), cloth),
                            corner(l.bone, add(add(l.at, l.half), up), unit(l.out), cloth), corner(l.bone, add(add(l.at, l.half), up), way, cloth), corner(l.bone, add(l.at, l.half), way, cloth)});
        }
        for (size_t i = 0; i + 1 < rows.size(); ++i) for (const int k : {0, 2, 4}) for (const bool back : {false, true}) {  // visible des deux cotes
            const unsigned a = rows[i][size_t(k)], b = rows[i][size_t(k + 1)], c = rows[i + 1][size_t(k)], d = rows[i + 1][size_t(k + 1)];
            if (back) { face(a, b, c); face(b, d, c); } else { face(a, c, b); face(b, c, d); }
        }
    }
    void end(figure::Part part) { skin.from[part + 1] = unsigned(skin.indices.size()); }
};

// ---- Mesures, en metres, pour un adulte de 1,54 m habille ; largeurs et epaisseurs ramenees de la moyenne d'ANSUR II (hommes, 1,76 m).
// Le buste, de l'entrejambe (0) au col : part du chemin des hanches a la base du cou.
struct Girth { double along, wide, front, back, square; };
constexpr Girth TRUNKS[figure::TRUNK] = {{-0.20, 0.060, 0.050, 0.060, 2.0}, {-0.13, 0.136, 0.086, 0.100, 2.2}, {-0.02, 0.158, 0.094, 0.114, 2.3}, {0.10, 0.156, 0.094, 0.106, 2.4}, {0.23, 0.145, 0.092, 0.094, 2.4},
    {0.37, 0.141, 0.092, 0.088, 2.4}, {0.52, 0.144, 0.097, 0.092, 2.5}, {0.67, 0.150, 0.103, 0.098, 2.6}, {0.80, 0.150, 0.096, 0.100, 2.6}, {0.90, 0.140, 0.080, 0.092, 2.5}, {0.965, 0.108, 0.062, 0.074, 2.2}, {1.02, 0.064, 0.054, 0.058, 2.0}, {1.09, 0.059, 0.052, 0.056, 2.0}};
using figure::BELT;
constexpr double COAT_OVER = 0.007;             // la veste par-dessus le pantalon
constexpr double BELT_WIDE = 0.020, BELT_THICK = 0.006;
// Le bras : metres avant l'epaule, puis part du bras (0 a 1), puis de l'avant-bras (1 a 2).
// Le poignet est celui des manches du jeu, une trentaine de millimetres sur huit cotes (survivor_male.anim) : la main en sort sans tuyau.
constexpr double ARMS[figure::ARM][3] = {{-0.036, 0.030, 0.034}, {-0.018, 0.049, 0.052}, {0.05, 0.057, 0.058}, {0.30, 0.053, 0.054}, {0.62, 0.047, 0.048}, {0.86, 0.044, 0.046}, {1.0, 0.045, 0.047}, {1.20, 0.049, 0.046}, {1.48, 0.043, 0.040}, {1.80, 0.033, 0.031}, {1.99, 0.030, 0.028}};  // place, largeur, epaisseur
constexpr int ARM_SIDES = 8, LEG_SIDES = 10, TRUNK_SIDES = 14;
constexpr double LEGS[figure::LEG][3] = {{0.0, 0.082, 0.088}, {0.12, 0.083, 0.088}, {0.40, 0.074, 0.078}, {0.72, 0.062, 0.066}, {0.90, 0.056, 0.060}, {1.0, 0.055, 0.060}, {1.13, 0.053, 0.057}, {1.36, 0.053, 0.060}, {1.66, 0.045, 0.049}, {1.98, 0.043, 0.047}};
constexpr double BALL = 0.115;                  // de la cheville a la base des orteils

Ring trunk_ring(int i, double over = 0) {
    const Girth& g = TRUNKS[i];
    return {i, g.along * avatar::TRUNK, g.wide + over, g.front + over, g.back + over, g.square};
}
// Un point de la peau du buste a cet angle (0 devant, positif a droite), et le dehors.
Tailor::Loop on_trunk(int i, double angle, double over, double half) {
    const Ring r = trunk_ring(i, over);
    const Vec3 at = rim(r, angle), next = rim(r, angle + 0.02), way = unit(sub(next, at));
    return {i, at, unit(cam::cross({0, 1, 0}, way)), cam::scale(way, half)};
}

void sew_trunk(Tailor& t) {
    std::vector<Ring> low, coat;
    for (int i = BELT; i >= 0; --i) low.push_back(trunk_ring(i));
    t.loft(low, TRUNK_SIDES, figure::TROUSERS, false, true);
    for (int i = figure::TRUNK - 1; i >= 2; --i) coat.push_back(trunk_ring(i, i >= figure::TRUNK - 2 ? 0.002 : COAT_OVER));
    // Le col se retourne vers l'interieur, le bas de la veste aussi : on voit une epaisseur, pas un bord coupant.
    Ring inside = coat.front(), hem = coat.back(), under = hem;
    inside.wide -= 0.012, inside.front -= 0.012, inside.back -= 0.012, inside.y = -0.030, inside.along -= 0.02;
    Ring lip = inside;
    lip.y = 0.004, lip.along = coat.front().along + 0.004;
    hem.y = -0.012, hem.along -= 0.012;
    under = hem, under.wide -= 0.010, under.front -= 0.010, under.back -= 0.010, under.y = -0.006, under.along -= 0.004;
    std::vector<Ring> whole{inside, lip};
    whole.insert(whole.end(), coat.begin(), coat.end());
    whole.push_back(hem);
    whole.push_back(under);
    t.loft(whole, TRUNK_SIDES, figure::COAT, true);  // ferme au fond du col : sans tete, on verrait le sol au travers
    // La fermeture, du col a la ceinture.
    std::vector<Tailor::Loop> zip;
    for (int i = figure::TRUNK - 2; i >= 2; --i) zip.push_back(on_trunk(i, 0, COAT_OVER - 0.001, 0.006));
    t.strap(zip, 0.003, figure::METAL);
    t.loft({{HEAD_BONE, 0.02, 0.046, 0.044, 0.046, 2, -0.075}, {figure::TRUNK - 2, -0.02, 0.050, 0.046, 0.050, 2, 0.0}}, 14, figure::SKIN);  // le cou, dans le col
}

void sew_belt(Tailor& t) {
    std::vector<Tailor::Loop> loops;
    for (int k = 0; k <= 32; ++k) {
        Tailor::Loop l = on_trunk(BELT, 2 * PI * k / 32, COAT_OVER, 1);
        l.half = {0, BELT_WIDE, 0};
        loops.push_back(l);
    }
    t.strap(loops, BELT_THICK, figure::GEAR);
    const double front = TRUNKS[BELT].front + COAT_OVER + BELT_THICK;
    t.box(BELT, {0, 0, -front - 0.002}, {0.024, 0, 0}, {0, 0.024, 0}, {0, 0, 0.004}, figure::METAL);
    t.box(BELT, {0, 0, -front - 0.005}, {0.013, 0, 0}, {0, 0.013, 0}, {0, 0, 0.003}, figure::GEAR);
}

// Le bord d'un etui sur la ceinture, dans le repere de son anneau : a l'aplomb de la hanche, un peu devant.
constexpr double HOLSTER_ANGLE = 1.12, HOLSTER_OUT = 0.030, HOLSTER_WIDE = 0.048, HOLSTER_DEEP = 0.026, HOLSTER_TALL = 0.120;
Mat4 holster_on_belt(int side) {
    const double a = side ? -HOLSTER_ANGLE : HOLSTER_ANGLE;
    Tailor::Loop l = on_trunk(BELT, a, COAT_OVER + BELT_THICK, 1);
    // La cuisse passe dessous : l'etui s'ecarte un peu vers le bas.
    const Vec3 out = l.out, y = unit(add(Vec3{0, 1, 0}, cam::scale(out, -0.16))), z = unit(sub(out, cam::scale(y, cam::dot(out, y)))), x = cam::cross(y, z);
    return columns(x, y, z, add(l.at, add(cam::scale(z, HOLSTER_OUT), {0, -0.012, 0})));
}
void sew_holsters(Tailor& t) {
    for (int side = 0; side < 2; ++side) {
        const Mat4 m = holster_on_belt(side);
        const auto box = [&](Vec3 at, Vec3 half, Cloth cloth) { t.box(BELT, apply(m, at), turn(m, {half.x, 0, 0}), turn(m, {0, half.y, 0}), turn(m, {0, 0, half.z}), cloth); };
        const double w = HOLSTER_WIDE, d = HOLSTER_DEEP, h = HOLSTER_TALL / 2;
        box({0, -h, -d}, {w, h, 0.003}, figure::LEATHER);
        box({0, -h - 0.018, d}, {w, h - 0.018, 0.003}, figure::LEATHER);  // devant plus bas : l'objet depasse et se saisit
        for (const double s : {-1.0, 1.0}) box({s * w, -h - 0.006, 0}, {0.003, h - 0.006, d}, figure::LEATHER);
        box({0, -2 * h, 0}, {w, 0.003, d}, figure::LEATHER);
        box({0, 0.012, -d - 0.004}, {0.020, 0.030, 0.003}, figure::GEAR);    // le passant, sur la ceinture
        box({0, -h - 0.030, d + 0.004}, {w + 0.003, 0.008, 0.002}, figure::GEAR);
    }
}

void sew_arms(Tailor& t) {
    for (int side = 0; side < 2; ++side) {
        std::vector<Ring> upper, lower;
        for (int i = 0; i < figure::ARM; ++i) {
            const double p = ARMS[i][0], along = p < 0 ? -p : p <= 1 ? -p * avatar::UPPER_ARM : -avatar::UPPER_ARM - (p - 1) * avatar::FOREARM;
            const Ring r{arm_bone(side) + i, along, ARMS[i][1], ARMS[i][2], ARMS[i][2], 2.1};
            if (i <= 6) upper.push_back(r);
            if (i >= 6) lower.push_back(r);
        }
        t.loft(upper, ARM_SIDES, figure::SLEEVES, true);
        t.loft(lower, ARM_SIDES, figure::CUFFS);
        // Le poignet de la manche : une bande a peine plus epaisse, biseautee aux deux bouts.
        const auto band = [&](double y, double over) { Ring r = lower.back(); r.wide += over, r.front += over, r.back += over, r.y = y, r.along += y; return r; };
        t.loft({band(0.034, 0.0005), band(0.028, 0.0045), band(0.004, 0.0045), band(-0.001, 0.0010), band(0.010, -0.004)}, ARM_SIDES, figure::CUFFS);
    }
}

void sew_legs(Tailor& t) {
    for (int side = 0; side < 2; ++side) {
        std::vector<Ring> thigh, shin, boot;
        for (int i = 0; i < figure::LEG; ++i) {
            const double p = LEGS[i][0], along = p <= 1 ? -p * avatar::THIGH : -avatar::THIGH - (p - 1) * avatar::SHIN;
            const Ring r{leg_bone(side) + i, along, LEGS[i][1], LEGS[i][2], LEGS[i][2], 2.1};
            if (i <= 5) thigh.push_back(r);
            if (i >= 5) shin.push_back(r);
            if (i >= 8) { Ring b = r; b.wide += 0.004, b.front += 0.004, b.back += 0.004; boot.push_back(b); }
        }
        t.loft(thigh, LEG_SIDES, figure::TROUSERS, true);
        t.loft(shin, LEG_SIDES, figure::SHINS);
        Ring top = boot.front(), rim_ = top;
        top.wide -= 0.012, top.front -= 0.012, top.back -= 0.012, top.y = -0.02, top.along -= 0.02;
        rim_.wide += 0.003, rim_.front += 0.003, rim_.back += 0.003, rim_.y = 0.022, rim_.along += 0.022;
        boot.insert(boot.begin(), rim_);
        boot.insert(boot.begin(), top);
        const int foot = leg_bone(side) + figure::LEG, toes = foot + 1;
        boot.push_back({foot, -avatar::HIPS + 0.045, 0.046, 0.058, 0.056, 2.2, 0.045 - avatar::ANKLES});
        t.loft(boot, LEG_SIDES, figure::BOOTS);
        // Le pied, du talon a la pointe : des coupes debout, larges devant, avec une semelle plus sombre.
        struct Slice { double z, half, top; };
        const Slice cuts[] = {{0.066, 0.020, 0.040}, {0.060, 0.034, 0.060}, {0.030, 0.039, 0.074}, {-0.020, 0.040, 0.078}, {-0.060, 0.043, 0.066}, {-0.105, 0.048, 0.052}, {-0.125, 0.049, 0.047}, {-0.160, 0.045, 0.040}, {-0.182, 0.032, 0.033}, {-0.190, 0.016, 0.026}};
        for (const bool sole : {false, true}) {
            constexpr int N = 8;
            const auto spot = [&](const Slice& c, int k) {  // dans le repere de la cheville
                const double a = 2 * PI * (k + 0.5) / N, high = sole ? 0.016 : c.top, y0 = sole ? 0.0 : 0.012, over = sole ? 0.003 : 0;
                return Vec3{(c.half + over) * power(std::sin(a), 3), (y0 + high) / 2 + (high - y0) / 2 * power(std::cos(a), 3) - avatar::ANKLES, c.z};
            };
            const auto put = [&](const Slice& c, int k, Vec3 out) { const bool front = c.z < -BALL; return t.corner(front ? toes : foot, add(spot(c, k), front ? Vec3{0, avatar::ANKLES, BALL} : Vec3{}), out, sole ? figure::LEATHER : figure::BOOTS); };
            const int count = int(std::size(cuts));
            for (int i = 0; i + 1 < count; ++i) for (int k = 0; k < N; ++k) {
                const Vec3 out = unit(cam::cross(sub(spot(cuts[i], k + 1), spot(cuts[i + 1], k)), sub(spot(cuts[i + 1], k + 1), spot(cuts[i], k))));
                const unsigned a = put(cuts[i], k, out), b = put(cuts[i], k + 1, out), c = put(cuts[i + 1], k, out), d = put(cuts[i + 1], k + 1, out);
                t.face(a, b, c);
                t.face(b, d, c);
            }
            for (const int end : {0, count - 1}) for (int k = 1; k + 1 < N; ++k) {
                const Vec3 out{0, 0, end ? -1.0 : 1.0};
                const unsigned a = put(cuts[end], 0, out), b = put(cuts[end], k, out), c = put(cuts[end], k + 1, out);
                if (end) t.face(a, b, c); else t.face(a, c, b);
            }
        }
    }
}

// Le sac sur le dos : un corps, une poche, une couverture roulee, et deux bretelles qui passent sur les epaules et sous les bras.
void sew_pack(Tailor& t) {
    constexpr int BACK = 7;
    const double deep = TRUNKS[BACK].back + COAT_OVER;
    t.box(BACK, {0, -0.030, deep + 0.062}, {0.140, 0, 0}, {0, 0.185, 0}, {0, 0, 0.060}, figure::GEAR);
    t.box(BACK, {0, 0.166, deep + 0.060}, {0.146, 0, 0}, {0, 0.012, 0}, {0, 0, 0.068}, figure::LEATHER);
    t.box(BACK, {0, -0.085, deep + 0.138}, {0.110, 0, 0}, {0, 0.090, 0}, {0, 0, 0.018}, figure::LEATHER);
    t.box(BACK, {0, 0.192, deep + 0.050}, {0.045, 0, 0}, {0, 0.016, 0}, {0, 0, 0.008}, figure::GEAR);  // la poignee, celle que l'on prend
    for (const double side : {-1.0, 1.0}) {
        t.box(BACK, {side * 0.075, 0.075, deep + 0.124}, {0.012, 0, 0}, {0, 0.095, 0}, {0, 0, 0.003}, figure::METAL);
        // Anneau, angle depuis le devant : du bas du dos, sous le bras, sur la poitrine, par-dessus l'epaule.
        const std::pair<int, double> path[] = {{4, 2.35}, {5, 1.75}, {6, 1.15}, {7, 0.78}, {8, 0.68}, {9, 0.76}, {10, 1.05}, {10, 1.95}, {9, 2.40}, {8, 2.60}};
        std::vector<Tailor::Loop> loops;
        for (const auto& [ring, angle] : path) {
            Tailor::Loop l = on_trunk(ring, side * angle, COAT_OVER + 0.001, 0.019);
            if (side < 0) l.half = cam::scale(l.half, -1);
            if (ring == 10) l.half = cam::scale(unit({side, 0, 0}), 0.019), l.out = {0, 1, 0}, l.at.y += 0.012;
            loops.push_back(l);
        }
        t.strap(loops, 0.009, figure::GEAR);
        Tailor::Loop buckle = on_trunk(7, side * 0.78, COAT_OVER + 0.010, 1);
        t.box(7, add(buckle.at, {0, -0.010, 0}), cam::scale(buckle.half, 0.022), {0, 0.012, 0}, cam::scale(buckle.out, 0.003), figure::METAL);
    }
}

// Tete et mains ne servent qu'a l'ombre : des volumes simples.
void sew_rest(Tailor& t) {
    std::vector<Ring> head;
    const double skull[][4] = {{0.112, 0.020, 0.030, 0.020}, {0.098, 0.052, 0.066, 0.060}, {0.055, 0.070, 0.088, 0.088}, {0.0, 0.072, 0.092, 0.090}, {-0.050, 0.062, 0.088, 0.066}, {-0.095, 0.040, 0.076, 0.030}, {-0.108, 0.018, 0.060, 0.010}};
    for (const auto& s : skull) head.push_back({HEAD_BONE, s[0], s[1], s[2], s[3], 2, s[0]});
    t.loft(head, 14, figure::SKIN, true, true);
    for (int side = 0; side < 2; ++side) {
        const int bone = arm_bone(side) + figure::ARM - 1;
        t.loft({{bone, 0.03, 0.026, 0.020, 0.020, 2, 0.03}, {bone, -0.03, 0.036, 0.018, 0.018, 2.4, -0.03}, {bone, -0.09, 0.042, 0.016, 0.016, 2.4, -0.09}, {bone, -0.165, 0.030, 0.011, 0.011, 2.4, -0.165}}, 10, figure::SKIN, true, true);
    }
}
}  // namespace

figure::Colours figure::plain() {
    constexpr unsigned char paint[CLOTHS][3] = {{200, 160, 130}, {44, 62, 88}, {44, 62, 88}, {44, 62, 88}, {52, 54, 58}, {52, 54, 58}, {40, 34, 30}, {58, 64, 60}, {34, 32, 30}, {150, 156, 164}};
    Colours c{};
    for (int i = 0; i < CLOTHS; ++i) c[size_t(i)] = {paint[i][0], paint[i][1], paint[i][2], 255};
    return c;
}

figure::Garment figure::garment(const std::vector<unsigned char>& vertices, const unsigned char* white) {
    std::map<unsigned, int> seen[CLOTHS];
    Garment out;
    for (size_t at = 0; at + avatar::VERTEX_BYTES <= vertices.size(); at += avatar::VERTEX_BYTES) {
        float bones[4];
        unsigned colour = 0;
        std::memcpy(bones, &vertices[at + 36], sizeof(bones));
        std::memcpy(&colour, &vertices[at + 12], 4);
        int cloth = -1;
        switch (int(bones[bones[2] >= bones[3] ? 0 : 1] + 0.1f)) {
        case avatar::STOMACH: case avatar::CHEST: cloth = COAT; break;
        case avatar::R_SHOULDER: case avatar::L_SHOULDER: cloth = SLEEVES; break;
        case avatar::R_ELBOW: case avatar::L_ELBOW: cloth = CUFFS; break;
        case avatar::R_HIP: case avatar::L_HIP: cloth = TROUSERS; break;
        case avatar::R_KNEE: case avatar::L_KNEE: cloth = SHINS; break;
        case avatar::R_FOOT: case avatar::L_FOOT: cloth = BOOTS; break;
        default: break;
        }
        if (cloth >= 0) ++seen[cloth][colour], ++out.cover[size_t(cloth)];
    }
    for (size_t cloth = 0; cloth < CLOTHS; ++cloth) if (!seen[cloth].empty()) {
        const auto most = std::max_element(seen[cloth].begin(), seen[cloth].end(), [](const auto& a, const auto& b) { return a.second < b.second; });
        auto& c = out.colour[cloth];
        std::memcpy(c.data(), &most->first, 4);
        if (white && c[0] > 235 && c[1] > 235 && c[2] > 235) std::copy(white, white + 3, c.begin());
        for (int k = 0; k < 3; ++k) c[size_t(k)] = (std::min)(c[size_t(k)], (unsigned char)(238));  // du blanc pur, son programme en referait une couleur choisie
        c[3] = 255;
    }
    return out;
}

void figure::Wardrobe::wear(const Garment& piece) {
    for (size_t i = 0; i < CLOTHS; ++i) if (piece.cover[i] >= 12 && piece.cover[i] >= best_.cover[i]) best_.cover[i] = piece.cover[i], best_.colour[i] = piece.colour[i];
}
figure::Colours figure::Wardrobe::colours() const {
    Colours out = plain();
    for (size_t i = 0; i < CLOTHS; ++i) if (best_.cover[i]) out[i] = best_.colour[i];
    return out;
}

figure::Skin figure::sew(const Colours& colours) {
    Tailor t{{}, colours};
    sew_trunk(t);
    sew_belt(t);
    sew_holsters(t);
    sew_arms(t);
    sew_legs(t);
    t.end(BODY);
    sew_pack(t);
    t.end(PACK);
    sew_rest(t);
    t.end(REST);
    return std::move(t.skin);
}

namespace {
double smooth(double t) { t = (std::max)(0.0, (std::min)(1.0, t)); return t * t * (3 - 2 * t); }
Mat4 sized(Mat4 m, double k) { for (int c = 0; c < 3; ++c) for (int l = 0; l < 3; ++l) m.at(l, c) *= k; return m; }
// Anneaux le long de deux os qui se plient. place : comme ARMS. bends : normale au plan du pli ; behind : 1 si « derriere » est du cote du pli
// (le coude), -1 s'il est a l'oppose (le genou). turned : radians dont le bout tourne autour de l'os.
struct Pipe { Vec3 from, middle, to, pole, root; double turned = 0, behind = 1, size = 1; };
Mat4 along(const Pipe& p, double place) {
    const Vec3 first = unit(sub(p.middle, p.from)), second = unit(sub(p.to, p.middle)), bends = unit(cam::cross(p.pole, unit(sub(p.to, p.from))));
    const Vec3 at = place < 0 ? add(p.from, cam::scale(first, place * p.size)) : place <= 1 ? add(p.from, cam::scale(sub(p.middle, p.from), place)) : add(p.middle, cam::scale(sub(p.to, p.middle), place - 1));
    // Pres du pli, l'anneau se met en biais ; a la racine, il suit le bassin ou le buste.
    const double over = smooth((place - 1) / 0.40 + 0.5);
    Vec3 way = unit(add(cam::scale(first, 1 - over), cam::scale(second, over)));
    if (const double rooted = 1 - smooth(place / 0.25); rooted > 0 && cam::length(p.root) > 0) way = unit(add(way, cam::scale(p.root, 0.8 * rooted)));
    Vec3 z = cam::scale(unit(cam::cross(way, bends)), p.behind);
    const Vec3 y = cam::scale(way, -1);
    if (place > 1 && p.turned != 0) { const double a = p.turned * smooth((place - 1) / 0.95); z = add(cam::scale(z, std::cos(a)), cam::scale(cam::cross(way, z), std::sin(a))); }
    // Le bout du coude, ou la rotule : un pli serre ne doit pas amincir le membre.
    const double sharp = std::sqrt((std::max)(0.0, (1 - cam::dot(first, second)) / 2)), bulge = 0.012 * sharp * (std::max)(0.0, 1 - std::abs(place - 1) / 0.15);
    return sized(columns(cam::cross(y, z), y, z, add(at, cam::scale(unit(sub(p.pole, cam::scale(way, cam::dot(p.pole, way)))), bulge * p.size))), p.size);
}
}  // namespace

figure::Bones figure::pose(const avatar::Body& body) {
    Bones out;
    const Vec3 hips = place(body.pelvis), neck = place(body.chest), up0 = turn(body.pelvis, {0, 1, 0}), up1 = turn(body.chest, {0, 1, 0});
    const double tall = cam::length(sub(neck, hips));
    for (int i = 0; i < TRUNK; ++i) {
        const double s = TRUNKS[i].along, t = (std::max)(0.0, (std::min)(1.0, s)), u = 1 - t;
        // Une courbe des hanches au cou, qui part et arrive dans l'axe de chacun ; les bouts la prolongent tout droit.
        const Vec3 c0 = add(hips, cam::scale(up0, tall / 3)), c1 = sub(neck, cam::scale(up1, tall / 3));
        Vec3 at = add(add(cam::scale(hips, u * u * u), cam::scale(c0, 3 * u * u * t)), add(cam::scale(c1, 3 * u * t * t), cam::scale(neck, t * t * t)));
        const Vec3 way = unit(add(add(cam::scale(sub(c0, hips), u * u), cam::scale(sub(c1, c0), 2 * u * t)), cam::scale(sub(neck, c1), t * t)));
        at = add(at, cam::scale(way, (s - t) * avatar::TRUNK * body.size));
        const double turned = smooth(t);
        Vec3 back = add(cam::scale(turn(body.pelvis, {0, 0, 1}), 1 - turned), cam::scale(turn(body.chest, {0, 0, 1}), turned));
        back = unit(sub(back, cam::scale(way, cam::dot(back, way))));
        out[size_t(i)] = sized(columns(cam::cross(way, back), way, back, at), body.size);
    }
    for (int side = 0; side < 2; ++side) {
        const avatar::Arm& a = body.arm[side];
        const Vec3 line = unit(sub(a.wrist, a.shoulder)), fore = unit(sub(a.wrist, a.elbow)), hinge = cam::scale(cam::cross(a.pole, line), side ? 1 : -1);
        const Pipe arm{a.shoulder, a.elbow, a.wrist, a.pole, {}, std::atan2(cam::dot(cam::cross(hinge, a.dorsal), fore), cam::dot(hinge, a.dorsal)), 1, body.size};
        for (int i = 0; i < ARM; ++i) out[size_t(arm_bone(side) + i)] = along(arm, ARMS[i][0]);
        const avatar::Leg& l = body.leg[side];
        const Pipe leg{l.hip, l.knee, l.ankle, unit(sub(l.pole, cam::scale(unit(sub(l.ankle, l.hip)), cam::dot(l.pole, unit(sub(l.ankle, l.hip)))))), cam::scale(up0, -1), 0, -1, body.size};
        for (int i = 0; i < LEG; ++i) out[size_t(leg_bone(side) + i)] = along(leg, LEGS[i][0]);
        const Mat4 foot = sized(moved(l.ankle) * rotation(l.foot), body.size);
        out[size_t(leg_bone(side) + LEG)] = foot;
        const double c = std::cos(l.toes), s = std::sin(l.toes);  // la pointe reste a plat quand le talon se leve
        out[size_t(leg_bone(side) + LEG + 1)] = foot * moved({0, -avatar::ANKLES, -BALL}) * columns({1, 0, 0}, {0, c, s}, {0, -s, c});
    }
    out[size_t(HEAD_BONE)] = sized(body.head * moved({0, 0, 0.075}), body.size);
    return out;
}

cam::Mat4 figure::holster(const Bones& bones, int side) { return bones[BELT] * holster_on_belt(side); }
double figure::forearm(double from_wrist) {
    const double p = 2 - from_wrist / avatar::FOREARM;
    for (int i = ARM - 1; i > 6; --i) if (p >= ARMS[i - 1][0]) { const double k = (std::min)(1.0, (p - ARMS[i - 1][0]) / (ARMS[i][0] - ARMS[i - 1][0])); return ARMS[i - 1][1] + (ARMS[i][1] - ARMS[i - 1][1]) * k; }
    return ARMS[6][1];
}
