// Poser un modele de personnage sur des articulations : petites rotations et os allonges. Le monde du jeu est en miroir : « au repos » se
// lit dans le repere du modele (droite vers -x, regard vers -z), le resultat dans celui de la tete au repos.
#pragma once
#include "core/camera_math.hpp"
#include <algorithm>
#include <cmath>

namespace limb {
using cam::Mat4;
using cam::Vec3;
inline Vec3 add(Vec3 a, Vec3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
inline Vec3 sub(Vec3 a, Vec3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline Vec3 unit(Vec3 v) { return cam::scale(v, 1 / (std::max)(1e-9, cam::length(v))); }
inline Vec3 place(const Mat4& m) { return {m.at(0, 3), m.at(1, 3), m.at(2, 3)}; }
inline Vec3 turn(const Mat4& m, Vec3 v) { return {m.at(0, 0) * v.x + m.at(0, 1) * v.y + m.at(0, 2) * v.z, m.at(1, 0) * v.x + m.at(1, 1) * v.y + m.at(1, 2) * v.z, m.at(2, 0) * v.x + m.at(2, 1) * v.y + m.at(2, 2) * v.z}; }
inline Vec3 apply(const Mat4& m, Vec3 p) { return add(turn(m, p), place(m)); }
inline Mat4 columns(Vec3 x, Vec3 y, Vec3 z, Vec3 at = {}) {
    Mat4 m;
    const Vec3 c[4] = {x, y, z, at};
    for (int k = 0; k < 4; ++k) { m.at(0, k) = c[k].x; m.at(1, k) = c[k].y; m.at(2, k) = c[k].z; }
    return m;
}
inline Mat4 moved(Vec3 by) { return columns({1, 0, 0}, {0, 1, 0}, {0, 0, 1}, by); }
inline Mat4 heading(double a) { return columns({std::cos(a), 0, -std::sin(a)}, {0, 1, 0}, {std::sin(a), 0, std::cos(a)}); }
inline Mat4 rotation(Mat4 m) { m.at(0, 3) = m.at(1, 3) = m.at(2, 3) = 0; return m; }
// Repere dont x suit ce sens et z penche vers side.
inline Mat4 basis(Vec3 way, Vec3 side) {
    const Vec3 x = unit(way);
    Vec3 z = sub(side, cam::scale(x, cam::dot(side, x)));
    if (cam::length(z) < 1e-4) z = std::abs(x.y) < 0.9 ? cam::cross(x, {0, 1, 0}) : cam::cross(x, {1, 0, 0});
    z = unit(z);
    return columns(x, cam::cross(z, x), z);
}
// Modele au repos -> repere de la tete au repos, sans rotation : le miroir du jeu.
inline Mat4 mirror() { Mat4 m; m.at(0, 0) = -1; return m; }
inline Vec3 seen(Vec3 p) { return {-p.x, p.y, p.z}; }  // meme chose pour un point

// Os allonge de from vers to. rest : ses deux bouts au repos ; back : son cote exterieur au repos (coude, genou), puis pole, apres.
inline Mat4 stretched(Vec3 from, Vec3 to, Vec3 pole, Vec3 rest_from, Vec3 rest_to, Vec3 back) {
    const Vec3 a = seen(rest_from), b = seen(rest_to);
    const Mat4 rest = basis(sub(b, a), back), now = basis(sub(to, from), pole);
    Mat4 longer;
    longer.at(0, 0) = cam::length(sub(to, from)) / (std::max)(1e-6, cam::length(sub(b, a)));
    return moved(from) * now * longer * cam::rigid_inverse(rest) * mirror() * moved(cam::scale(rest_from, -1));
}
// Inverse d'une matrice quelconque sans deplacement : largeur, longueur et epaisseur differentes.
inline Mat4 inverse(const Mat4& m) {
    const Vec3 a{m.at(0, 0), m.at(1, 0), m.at(2, 0)}, b{m.at(0, 1), m.at(1, 1), m.at(2, 1)}, c{m.at(0, 2), m.at(1, 2), m.at(2, 2)};
    const Vec3 x = cam::cross(b, c), y = cam::cross(c, a), z = cam::cross(a, b);
    const double size = cam::dot(a, x), k = std::abs(size) < 1e-15 ? 0 : 1 / size;
    Mat4 r;
    const Vec3 rows[3] = {x, y, z};
    for (int l = 0; l < 3; ++l) { r.at(l, 0) = rows[l].x * k; r.at(l, 1) = rows[l].y * k; r.at(l, 2) = rows[l].z * k; }
    return r;
}
}  // namespace limb
