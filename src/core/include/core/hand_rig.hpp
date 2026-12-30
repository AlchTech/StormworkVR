// Mains du personnage, articulees comme les notres. Le modele du jeu a cinq doigts de deux phalanges, mais ne sait les plier que d'un
// bloc : chaque sommet est ici rattache a son doigt, et chaque anneau du doigt pose sur l'articulation de notre main. Calcul pur.
#pragma once
#include "core/avatar.hpp"
#include <vector>

namespace hand_rig {
constexpr int PER_HAND = 11, BONES = avatar::BONES + 2 * PER_HAND;  // paume, puis deux os par doigt, pouce d'abord ; le jeu en accepte 64
struct Rig {
    std::vector<unsigned char> vertices;      // au format du jeu, rattaches a nos os
    std::vector<unsigned> indices;
    avatar::Skeleton skeleton;
    // Gauche, droite ; milieu des anneaux au repos : pour chaque doigt, sa base, son milieu, son bout.
    cam::Vec3 ring[2][5][3];
};
// file : survivor_male_hands.anim ou survivor_female_hands.anim. Faux si le modele n'est pas celui que l'on connait.
bool read(const std::vector<unsigned char>& file, Rig& out);
void paint(Rig& rig, const unsigned char colour[4]);
// Couleur des mains dans une piece du jeu, telle qu'il la garde en memoire : la peau, ou des gants. Faux si elle n'a pas de main.
bool colour_of(const std::vector<unsigned char>& vertices, unsigned char out[4]);
// placed : modele -> tete au repos ; body : le corps, deja pose. Rend de quoi remplir bone_matrices.
std::vector<cam::Mat4> pose(const Rig& rig, const avatar::Body& body, const cam::Mat4& placed, const avatar::Wish& wish);
}
