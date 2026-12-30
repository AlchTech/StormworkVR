// Le modele du corps du joueur, au format des personnages du jeu : son programme le dessine et l'eclaire. Des anneaux le long du buste et de
// chaque membre, chacun son propre os : un coude ou un genou plie sans s'ecraser. La ceinture, ses deux etuis et le sac a dos sont faits sur lui.
#pragma once
#include "core/avatar.hpp"
#include <array>
#include <vector>

namespace figure {
enum Cloth { SKIN, COAT, SLEEVES, CUFFS, TROUSERS, SHINS, BOOTS, GEAR, LEATHER, METAL, CLOTHS };
using Colours = std::array<std::array<unsigned char, 4>, CLOTHS>;
Colours plain();                             // une tenue de mer sobre, tant que celle du joueur n'est pas connue
// Ce qu'une piece du jeu (corps, pull, pantalon, bottes, gilet...), telle qu'il la garde en memoire, couvre du corps : pour chaque region, sa
// couleur la plus frequente et combien de sommets elle y a. white : par quoi le programme du jeu remplace le blanc de cette piece ; nul : rien.
struct Garment { Colours colour{}; std::array<int, CLOTHS> cover{}; };
Garment garment(const std::vector<unsigned char>& vertices, const unsigned char* white = nullptr);
// Les pieces portees ensemble : sur chaque region, la plus detaillee est par-dessus.
class Wardrobe {
public:
    void wear(const Garment& piece);
    Colours colours() const;
private:
    Garment best_;
};

enum Part { BODY, PACK, REST, PARTS };       // ce que voit le joueur ; le sac sur son dos et ses bretelles ; tete et mains, pour l'ombre
struct Skin { std::vector<unsigned char> vertices; std::vector<unsigned> indices; unsigned from[PARTS + 1] = {}; };
Skin sew(const Colours& colours);

constexpr int TRUNK = 13, ARM = 11, LEG = 10, BONES = TRUNK + 2 * ARM + 2 * (LEG + 2) + 1;  // anneaux, puis pied et pointe, puis tete ; le jeu en accepte 64
using Bones = std::array<cam::Mat4, BONES>;
Bones pose(const avatar::Body& body);         // dans le repere de la tete au repos

// Ou se porte le materiel. Un etui : y vers le haut, z vers l'exterieur de la hanche.
constexpr int BELT = 4;                       // l'anneau de la ceinture
cam::Mat4 holster(const Bones& bones, int side);  // 0 droite, 1 gauche ; le bord de l'etui, la ou l'objet entre
double forearm(double from_wrist);            // rayon de la manche a cette distance du poignet : la tablette s'y sangle
}
