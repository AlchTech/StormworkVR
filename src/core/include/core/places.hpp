// Interrupteurs et echelles poses dans le monde du jeu. Ses fichiers « tiles » donnent leur place exacte, mais rien ne les
// distingue a l'ecran : un interrupteur est peint sur un mur. On reconnait donc ou l'on est aux objets fixes que le jeu
// dessine (chacun a sa position, au millimetre, dans une case de 1000 m), et l'on en deduit ou sont les autres. Calcul pur.
#pragma once
#include "core/camera_math.hpp"
#include <string>
#include <unordered_map>
#include <vector>

namespace places {
struct Switch {
    std::string label;       // en anglais, tel que dans le jeu : « Lights », « Shutter »
    int kind = 0;            // 0 : interrupteur ou porte ; 2 : etabli, 3 : achat, 4 : penderie
    cam::Mat4 place, back;   // boite -> repere donne, et l'inverse
    cam::Vec3 half;          // demi-dimensions
    bool has(cam::Vec3 p, double margin = 0) const;
    double meets(cam::Vec3 from, cam::Vec3 to) const;  // ou la ligne de from vers to entre dans la boite : 1 en to, infini si jamais
};
struct Ladder {
    cam::Mat4 place, back;   // pied de l'echelle, y vers le haut
    double height = 0;
    bool has(cam::Vec3 p) const;
    cam::Vec3 middle(cam::Vec3 p) const;  // entre les montants, a cette hauteur
    cam::Vec3 into() const;               // droit devant, vers le mur
    bool top(cam::Vec3 p) const;          // plus de barreau au-dessus
};
struct Tile {
    std::vector<Switch> switches;
    std::vector<Ladder> ladders;
    std::vector<cam::Mat4> marks;  // objets fixes auxquels on la reconnait
};
Tile read(const std::string& xml);
const char* hint(const Switch& s, bool bare = false);  // conseil a montrer pres de la main

class Map {
public:
    void add(Tile tile);
    size_t switches() const;
    // Une image : begin(), puis chaque objet dessine. world : sa place dans le monde du jeu, 16 nombres.
    void begin();
    void drawn(const float* world, const cam::Mat4& to_rest);
    // Ceux de l'image precedente a moins de range metres du repere de la tete au repos.
    const std::vector<Switch>& near_switches() const { return switches_; }
    // Ou viser depuis les yeux, au plus pres de ce point, pour que le jeu designe cet interrupteur : des boites se chevauchent.
    cam::Vec3 aim(size_t index, cam::Vec3 eyes, cam::Vec3 touched) const;
    const std::vector<Ladder>& near_ladders() const { return ladders_; }
    // Un objet dessine a cette place du monde fait-il partie d'un batiment ? Alors ses echelles sont toutes connues : une
    // rambarde ou une etagere n'en est pas une.
    bool built(const double at[3]) const;
private:
    struct Mark { int tile, mark, quarter; };
    struct Seen { int tile = 0, votes = 0; long long x = 0, z = 0; cam::Mat4 place; };
    static long long cell(double x, double y, double z);
    std::vector<Tile> tiles_;
    std::unordered_multimap<long long, Mark> marks_;
    std::vector<Seen> seen_;
    std::vector<Switch> switches_;
    std::vector<Ladder> ladders_;
};
}  // namespace places
