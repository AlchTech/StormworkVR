// Le corps physique de ce qui porte le joueur : le bateau sous ses pieds ou au bout de ses mains. Voir core/recoil.
#pragma once
#include "core/camera_math.hpp"
#include <cstdint>

namespace carrier {
// Rendre au bateau, en ce point, l'elan que l'on vient de donner au corps du joueur. own : un corps du personnage, d'ou part la recherche.
// speed : vitesse de ce qui nous porte. Faux : terre ferme, ou rien de sur.
bool recoil(uint8_t* own, cam::Vec3 given, cam::Vec3 from, cam::Vec3 speed);
// La vitesse exacte du bateau en ce point, rotation comprise, d'apres la physique du jeu. about : a peu pres, pour le reconnaitre.
bool speed(uint8_t* own, cam::Vec3 from, cam::Vec3 about, cam::Vec3& exact);
}
