// Comment chaque equipement se tient. Le jeu dessine ses modeles « tenus » autour de l'os de la main, bras en croix : doigts vers -x, pouce vers
// -z, dos de la main vers +y (releves du 29/12 : pouce en haut, dos vers l'exterieur). Trois exceptions : le pistolet, incline dans son modele ;
// les jumelles, que le jeu tient debout et que l'on veut porter a ses yeux ; et ce qui est attache aux doigts ou se tient par une poignee eloignee.
// Mesures prises sur les modeles du jeu, en metres.
#pragma once
#include "core/moving_parts.hpp"

inline parts::Hold item_hold(int id) {
    parts::Hold h;
    const auto at_fingers = [&] { h.palm = {}; h.centred = false; return h; };
    const auto gun = [&](cam::Vec3 grip, cam::Vec3 sight, cam::Vec3 fore) { h.palm = grip, h.sight = sight, h.fore = fore, h.centred = false, h.weapon = true; return h; };
    const auto sights = [&](cam::Vec3 front, cam::Vec3 rear, cam::Vec3 aside) { h.front = front, h.rear = rear, h.aside = aside; };
    switch (id) {
    case 6: case 17: h.ahead = {0, 0, -1}, h.up = {1, 0, 0}, h.palm = {-0.085, 0, 0}, h.side = 0.031; return h;
    case 10: h.palm = {-0.085, -0.025, -0.005}, h.centred = false; return h;     // par le haut ; la bouteille pend dessous
    case 21: h.palm = {-0.055, 0, 0}, h.side = 0.086; return h;                  // a deux mains, par les cotes
    case 20: h.palm = {-0.205, 0, 0.10}; return h;                               // sous l'antenne
    case 28: case 30: case 31: case 32: case 41: return at_fingers();
    case 36: case 38: case 40: h.up = {0, 1, 0}; return at_fingers();            // un chargeur, debout dans le poing
    case 13: sights({-0.120, -0.030, -0.0580}, {-0.090, -0.030, -0.0600}, {0, 0.0060, 0}); return gun({-0.055, -0.030, 0.035}, h.front, {});
    case 33: sights({-0.207, 0, -0.0185}, {0.217, 0, -0.0180}, {0, 0.0125, 0}); return gun({0.305, 0, 0.10}, h.front, {-0.10, 0, 0.010});
    case 35: h.ahead = {-1, 0.012, 0.004}, h.up = {0.006, 0.761, -0.649}; sights({-0.2234, 0.0336, -0.0646}, {-0.0524, 0.0315, -0.0653}, {-0.0001, -0.0036, -0.0042}); return gun({-0.075, -0.054, 0.006}, h.front, {});
    case 37: h.glass = {-0.0383, 0.0006, -0.0719}, h.wide = 0.0092, h.tall = 0.0072; return gun({0.025, 0, 0.105}, {-0.30, 0.0006, -0.0719}, {-0.21, 0, 0.030});
    case 39: sights({-0.3150, 0, -0.0470}, {0.0980, 0, -0.0465}, {0, 0.0050, 0}); return gun({0.105, 0, 0.105}, h.front, {-0.23, 0, 0.010});
    default: return h;
    }
}
// Quelle munition va dans quelle arme ; 0 : ce n'en est pas une.
inline int ammo_of(int weapon) { switch (weapon) { case 13: return 14; case 33: return 34; case 35: return 36; case 37: return 38; case 39: return 40; default: return 0; } }
