#include "core/harness.hpp"
#include "core/figure.hpp"
#include "core/pack.hpp"
#include <algorithm>
#include <cmath>
#include <cstring>

namespace {
using cam::Vec3;
struct Colour { unsigned char r, g, b; };
constexpr Colour CLOTH{58, 64, 60}, EDGE_CLOTH{34, 32, 30}, POUCH{196, 200, 200}, BUCKLE{236, 126, 30}, METAL{150, 156, 164};  // comme sur le dos ; fond clair : les objets du jeu sont presque tous noirs
Vec3 plus(Vec3 a, Vec3 b, double k) { return {a.x + b.x * k, a.y + b.y * k, a.z + b.z * k}; }

struct Builder {
    parts::Model model;
    unsigned corner(Vec3 at, Vec3 normal, Colour colour) {
        const float place[3] = {float(at.x), float(at.y), float(at.z)}, out[3] = {float(normal.x), float(normal.y), float(normal.z)};
        const unsigned char paint[4] = {colour.r, colour.g, colour.b, 255};
        unsigned char raw[parts::VERTEX_BYTES];
        std::memcpy(raw, place, 12);
        std::memcpy(raw + 12, paint, 4);
        std::memcpy(raw + 16, out, 12);
        model.vertices.insert(model.vertices.end(), raw, raw + sizeof(raw));
        return model.vertex_count++;
    }
    void triangle(unsigned a, unsigned b, unsigned c) {
        for (const unsigned i : {a, b, c}) model.order.push_back(static_cast<unsigned short>(i));
        model.index_count += 3;
    }
    // Un pave : son centre, trois demi-axes. Faces tournees vers l'exterieur.
    void box(Vec3 at, Vec3 x, Vec3 y, Vec3 z, Colour colour) {
        const Vec3 axes[3] = {x, y, z};
        for (int a = 0; a < 3; ++a) for (double side : {-1.0, 1.0}) {
            const Vec3 u = axes[(a + 1) % 3], v = axes[(a + 2) % 3], out = cam::scale(axes[a], side), n = cam::scale(out, 1 / cam::length(out)), middle = plus(at, out, 1);
            const unsigned first = model.vertex_count;
            for (const auto& [p, q] : {std::pair{-1, -1}, {1, -1}, {1, 1}, {-1, 1}}) corner(plus(plus(middle, u, p), v, q), n, colour);
            const bool turns = cam::dot(cam::cross(u, v), n) > 0;
            triangle(first, first + (turns ? 1 : 2), first + (turns ? 2 : 1));
            triangle(first, first + (turns ? 2 : 3), first + (turns ? 3 : 2));
        }
    }
    // Une sangle plate d'un point a l'autre ; flat : sa largeur.
    void strap(Vec3 a, Vec3 b, Vec3 flat, double wide, Colour colour) {
        const Vec3 way{(b.x - a.x) / 2, (b.y - a.y) / 2, (b.z - a.z) / 2}, across = cam::cross(way, flat);
        box({(a.x + b.x) / 2, (a.y + b.y) / 2, (a.z + b.z) / 2}, cam::scale(way, 1.03), cam::scale(flat, wide / 2 / cam::length(flat)), cam::scale(across, 0.005 / cam::length(across)), colour);
    }
};

// Le sac tenu par sa poignee, ouvert : un fond clair, des parois, une cloison entre chaque compartiment, et le rabat qui pend dessous.
parts::Model make_bag() {
    Builder b;
    constexpr double W = Pack::WIDE, H = Pack::TALL, D = Pack::DEEP, WALL = 0.006, INNER = 0.050;
    b.box({0, 0, -0.004}, {W, 0, 0}, {0, H, 0}, {0, 0, 0.004}, POUCH);
    b.box({0, 0, -0.012}, {W + WALL, 0, 0}, {0, H + WALL, 0}, {0, 0, 0.005}, CLOTH);
    for (double side : {-1.0, 1.0}) {
        b.box({side * (W + WALL / 2), 0, D / 2 - 0.004}, {WALL, 0, 0}, {0, H + WALL, 0}, {0, 0, D / 2}, CLOTH);
        b.box({0, side * (H + WALL / 2), D / 2 - 0.004}, {W, 0, 0}, {0, WALL, 0}, {0, 0, D / 2}, CLOTH);
        b.box({side * (W + WALL / 2), 0, D}, {WALL + 0.001, 0, 0}, {0, H + WALL + 0.001, 0}, {0, 0, 0.002}, METAL);  // la fermeture, ouverte
        b.box({0, side * (H + WALL / 2), D}, {W, 0, 0}, {0, WALL + 0.001, 0}, {0, 0, 0.002}, METAL);
        b.box({side * 0.042, H + 0.022, D / 2}, {0.006, 0, 0}, {0, 0.018, 0}, {0, 0, 0.008}, EDGE_CLOTH);            // la poignee
    }
    b.box({0, H + 0.040, D / 2}, {0.048, 0, 0}, {0, 0.007, 0}, {0, 0, 0.010}, EDGE_CLOTH);
    for (int i = 0; i < Pack::SPACES; ++i) {
        const Vec3 c = Pack::space_place(i), h = Pack::space_half(i);
        if (c.x + h.x < W - 0.02) b.box({c.x + h.x + 0.003, c.y, INNER / 2}, {0.003, 0, 0}, {0, h.y + 0.003, 0}, {0, 0, INNER / 2}, EDGE_CLOTH);  // a sa droite
        if (i >= 3) b.box({c.x, c.y + h.y + 0.003, INNER / 2}, {h.x + 0.003, 0, 0}, {0, 0.003, 0}, {0, 0, INNER / 2}, EDGE_CLOTH);                // au-dessus
    }
    const Vec3 falls{0, -0.080, -0.030};
    b.box({0, -H - WALL - 0.080, D - 0.034}, {W * 0.94, 0, 0}, falls, cam::scale(cam::cross({1, 0, 0}, falls), 0.005 / cam::length(falls)), CLOTH);
    b.box({0, -H - WALL - 0.130, D - 0.044}, {0.030, 0, 0}, {0, 0.010, 0}, {0, 0, 0.008}, BUCKLE);
    return std::move(b.model);
}

parts::Model make_tablet() {
    Builder b;
    constexpr Colour CASE{58, 62, 68}, SCREEN{12, 15, 18}, EDGE{236, 126, 30};
    constexpr double W = 0.5, H = W * 2 / 3, FRAME = 0.030;  // en largeurs d'ecran ; z en metres
    b.box({0, 0, -0.0065}, {W + FRAME, 0, 0}, {0, H + FRAME, 0}, {0, 0, 0.006}, CASE);
    b.box({0, 0, -0.0006}, {W, 0, 0}, {0, H, 0}, {0, 0, 0.0006}, SCREEN);
    for (double side : {-1.0, 1.0}) b.box({side * (W + FRAME + 0.006), 0, -0.0055}, {0.006, 0, 0}, {0, H * 0.45, 0}, {0, 0, 0.0035}, EDGE);
    return std::move(b.model);
}

parts::Model make_straps() {
    Builder b;
    // Serrees sur la manche du corps, a dix centimetres du poignet ; l'ecran est a 13 mm au-dessus d'elle (voir locate_tablet).
    const double middle = figure::forearm(0.105);
    for (double x : {-0.036, 0.036}) {
        const double sleeve = figure::forearm(0.105 - x), ARM = sleeve + 0.007, DEEP = (middle + sleeve + 0.013 + 0.007 - 0.010) / 2;
        constexpr int PIECES = 12;
        const auto around = [&](int i) { const double a = 3.141592654 * i / PIECES; return Vec3{x, ARM * std::cos(a), -0.010 - 2 * DEEP * std::sin(a)}; };
        for (int i = 0; i < PIECES; ++i) b.strap(around(i), around(i + 1), {1, 0, 0}, 0.020, CLOTH);
    }
    return std::move(b.model);
}

}

const parts::Model& harness::bag() { static const parts::Model model = make_bag(); return model; }
const parts::Model& harness::tablet() { static const parts::Model model = make_tablet(); return model; }
const parts::Model& harness::straps() { static const parts::Model model = make_straps(); return model; }
