// L'action et la reaction. Le mod donne une vitesse au corps du joueur ; s'il ne la prend a personne, c'est une poussee venue de nulle part.
// Or le personnage adhere au pont (frottement 10) : le bateau heritait de tout, 4,5 m/s moteur coupe contre une paroi, 0,8 en marchant sur un
// boudin (parties du 25/12). Ici, ce qui porte le joueur recoit l'elan oppose, au point d'appui : comme de vrais pas, une vraie traction.
// Dans le monde du jeu, metres, kilos, secondes. Calcul pur.
#pragma once
#include "core/camera_math.hpp"
#include <cmath>

namespace recoil {
struct Carrier {
    double lightness = 0;               // un sur sa masse ; 0 : la terre ferme, que rien ne deplace
    double turns[3][3]{};               // inverse de son inertie, dans le monde
    cam::Vec3 at, speed, spin;          // centre de gravite, vitesse, rotation en radians par seconde
};
// Au plus ce que gagne le bateau en une fois, metres par seconde et radians par seconde : au-dela, quelque chose est faux, on ne touche a rien.
constexpr double MOST = 1.0, MOST_SPIN = 1.0;

// given : elan donne au corps, en kilos metres par seconde ; from : le point d'appui. Faux : rien a faire.
inline bool take(Carrier& c, cam::Vec3 given, cam::Vec3 from) {
    if (!(c.lightness > 0) || !(cam::length(given) > 0) || !std::isfinite(given.x + given.y + given.z)) return false;
    const cam::Vec3 r{from.x - c.at.x, from.y - c.at.y, from.z - c.at.z}, p{-given.x, -given.y, -given.z};
    const double t[3] = {r.y * p.z - r.z * p.y, r.z * p.x - r.x * p.z, r.x * p.y - r.y * p.x};
    const cam::Vec3 dv = cam::scale(p, c.lightness);
    double dw[3]{};
    for (int i = 0; i < 3; ++i) for (int j = 0; j < 3; ++j) dw[i] += c.turns[i][j] * t[j];
    if (!(cam::length(dv) < MOST) || !(cam::length({dw[0], dw[1], dw[2]}) < MOST_SPIN)) return false;
    c.speed = {c.speed.x + dv.x, c.speed.y + dv.y, c.speed.z + dv.z};
    c.spin = {c.spin.x + dw[0], c.spin.y + dw[1], c.spin.z + dw[2]};
    return true;
}
}
