// Les pieds du joueur debout. Pose, un pied ne glisse plus : c'est le pont qui passe dessous. En marchant, un pas complet a gauche, un a
// droite, d'autant plus longs et rapides qu'il avance ; sur place, il se replace quand la tete s'est deplacee ou que le corps a tourne.
// Longueurs et cadence d'une personne de cette taille (Alexander, 1976 : la foulee croit avec la vitesse, en part de la jambe). Calcul pur,
// repere de la tete au repos.
#pragma once
#include "core/avatar.hpp"

class Footwork {
public:
    struct Input {
        cam::Vec3 neck, moved;                            // base du cou ; de combien la vue a avance sur le pont depuis l'image d'avant
        double turned = 0, spun = 0;                      // cap du buste ; de combien le pont a tourne dans ce repere
        double ground = 0, size = 1, now = 0;             // hauteur du sol ; taille du corps ; secondes
    };
    avatar::Stand update(const Input& in);
    void forget() { last_ = -1; }
    double pace() const { return cam::length(speed_); }   // metres par seconde
    bool walking() const { return walks_; }
    static avatar::Stand settled(cam::Vec3 neck, double turned, double down, double size = 1);
private:
    void step(double dt, const Input& in, double down);
    void shuffle(double dt, const Input& in, double down);
    struct Swing { bool on = false; avatar::Foot from; double part = 0, lasts = 0.3; } swing_[2];
    avatar::Stand stand_;
    cam::Vec3 speed_, neck_;
    double last_ = -1, phase_ = 0, first_ = 0, aside_ = 0, off_since_ = 0, stopped_at_ = -9;
    bool walks_ = false, backwards_ = false;
};
