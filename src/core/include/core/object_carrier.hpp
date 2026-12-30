// Objets du decor portes a la main (caisse, chaise, bouteille). La geometrie dit lequel la main touche : il est
// dessine dans la main tout de suite. S'il ne bouge pas dans le jeu, celui-ci ne l'a pas pris : il revient a sa place.
#pragma once
#include "core/camera_math.hpp"
#include <vector>

class ObjectCarrier {
public:
    // Repere de la tete au repos ; at : position de l'objet dans le monde ; settle : comment il se place dans la main, repere de la main ;
    // should_move : de combien le jeu a du le deplacer. S'il n'a pas bouge, il ne l'a pas pris.
    struct Hold { bool on = false; cam::Mat4 grip; double at[3] = {}; cam::Mat4 settle; double should_move = 0; cam::Vec3 origin{1e9, 0, 0}; bool physical = false; };  // at, origin : ou il etait, dans le monde et par rapport a nous ; physical : porte par son corps physique, il est pris aussitot
    void begin() { ++frame_; }
    // Images depuis que le jeu n'a plus dessine l'objet porte.
    unsigned long long unseen(int hand) const { return hands_[hand].stage == CARRIED || hands_[hand].stage == STRAY ? frame_ - hands_[hand].seen : 0; }
    cam::Vec3 real_place(int hand) const { return hands_[hand].real; }  // ou le jeu le tient, repere de la tete au repos
    // Ou la main le veut, et ou il est vraiment, dans la derniere image ou il a ete dessine. Faux : pas encore vu.
    bool places(int hand, cam::Mat4& wanted, cam::Mat4& real) const;
    void hold(int hand, const Hold& hold);
    void pass(int from, int to, const cam::Mat4& grip);  // l'autre main le prend, la ou il est
    bool carrying(int hand) const { return hands_[hand].stage == CARRIED || hands_[hand].stage == STRAY; }
    bool missed(int hand) const { return hands_[hand].stage == MISSED; }
    bool busy() const { return hands_[0].stage != FREE || hands_[1].stage != FREE; }
    // Un modele va etre dessine. Vrai : utiliser out a la place de world.
    bool draw(unsigned buffer, const float* world, const cam::Mat4& to_rest, float* out);
private:
    // TAKEN : dans la main a l'image, le jeu n'a pas encore repondu. FALLING : rejoint la place que lui donne le jeu.
    // WATCHED : main rouverte avant la reponse du jeu ; s'il bouge ensuite, le jeu le tient quand meme : STRAY.
    enum Stage { FREE, TAKEN, CARRIED, MISSED, FALLING, WATCHED, STRAY };
    static constexpr unsigned long long PATIENCE = 40, FALL = 40, SETTLES = 8, COMES = 8, WATCH = 60;  // images ; SETTLES : lache, mais deja presque dans la main
    static constexpr double WITH = 0.10, AWAY = 0.28;  // metres : dans la main ; arrete en chemin, le montrer ou il est
    struct Hand {
        Stage stage = FREE;
        Hold now;
        cam::Mat4 first, offset, left;     // place d'origine ; objet dans la main ; objet au lacher
        bool placed = false;
        unsigned shown = 0;                // images depuis la prise
        unsigned long long since = 0, seen = 0;
        cam::Vec3 real;
        cam::Mat4 wanted, pose;            // ou la main le veut, ou il est
        bool physical = false;
        double from[3] = {}, at[3] = {};   // dans le monde : a la prise, et maintenant
        // Un equipement se dessine en plusieurs modeles, chacun tourne a sa facon. Le premier fait foi ; les autres le suivent, fixes a
        // lui. Mesurer la rotation tantot sur l'un, tantot sur l'autre le ferait tourner sans fin.
        struct Piece { unsigned buffer = 0; bool fixed = false; cam::Mat4 place, on_main; unsigned long long at = 0; };
        std::vector<Piece> pieces;
        cam::Mat4 drawn;                   // ou le premier vient d'etre dessine
    } hands_[2];
    unsigned long long frame_ = 0;
};
