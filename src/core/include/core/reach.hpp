// Longueur des bras. Pres du corps, la main virtuelle suit la vraie ; au-dela de 30 cm des epaules elle va un peu plus
// loin, de plus en plus (technique « Go-Go », Poupyrev et coll., 1996) : tout s'atteint sans tendre le bras.
// Calcul pur.
#pragma once
#include "core/camera_math.hpp"
#include <algorithm>

namespace reach {
constexpr double NATURAL = 0.30, ARM = 0.65;  // metres : a l'identique jusque-la ; bras tendu
// Milieu des epaules, a partir du milieu des yeux et de la direction du regard : tourner la tete ne bouge pas les mains.
inline cam::Vec3 shoulders(cam::Vec3 eyes, cam::Vec3 forward) { return {eyes.x - forward.x * 0.10, eyes.y - forward.y * 0.10 - 0.25, eyes.z - forward.z * 0.10}; }
// Assis, la main bute sur la cuisse ou le siege vers 55 cm sous les yeux, et le personnage, lui, est debout : au-dessous de
// la taille, elle descend deux fois plus vite, jusqu'au sol (option « stand toggle » de Half-Life: Alyx). under : de combien
// la main est sous les epaules.
constexpr double WAIST = 0.17, SITTING = 1.38, RISEN = 1.48;  // metres : sous les epaules ; hauteur d'yeux d'un joueur assis, au plus, puis d'un joueur leve
inline double deeper(double under) { const double d = under - WAIST; return d > 0 ? 1.2 * d * d / (d + 0.06) : 0; }
// De combien deplacer la main. percent : portee du bras tendu, 100 pour ne rien changer.
inline cam::Vec3 extend(cam::Vec3 hand, cam::Vec3 from, double percent) {
    const cam::Vec3 way{hand.x - from.x, hand.y - from.y, hand.z - from.z};
    const double size = cam::length(way);
    if (size <= NATURAL || percent <= 100) return {};
    const double beyond = (std::min)(size, ARM + 0.10) - NATURAL, room = ARM - NATURAL;
    return cam::scale(way, ARM * (percent / 100 - 1) * beyond * beyond / (room * room) / size);
}
}
