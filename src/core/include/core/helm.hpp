// Barre, volant ou guidon tenu a une ou deux mains. Pour le jeu, c'est un poste : il faut le prendre (touche siege, en le
// visant), puis diriger a gauche ou a droite. Ici : saisir la barre prend le poste, la tourner dirige, et elle revient
// au milieu quand on la lache. Calcul pur.
#pragma once
#include "core/camera_math.hpp"

class Helm {
public:
    struct Input {
        bool holding[2] = {false, false};
        double hand[2] = {0, 0};       // angle de chaque main autour de l'axe, dans le repere de la barre
        double sign = 1;               // 1 si cet angle croit vers la droite du pilote
        bool aimed = false;            // le personnage regarde la barre
        bool unsure = false;           // le jeu ne dit plus sa posture : ne rien redemander, une seconde demande le releverait
        bool settled = true;           // assis depuis un instant : le jeu ne deplace plus le corps
        bool seated = false;           // le personnage est a ce poste (mesure : ses yeux sont a leur place)
        double full = 1.4, most = 2.1;  // radians : angle qui dirige a fond ; butee
        unsigned long long now = 0;
    };
    struct Output {
        bool held = false, seat_key = false;
        double steer = 0;              // -1 a gauche, 1 a droite
    };
    Output update(const Input& input);
    bool taken() const { return seated_; }           // le poste est a nous, et la main l'a rejoint
    bool asking() const { return stage_ == TAP; }  // le poste vient d'etre demande
    double angle() const { return angle_; }  // a montrer, dans le repere de la barre
private:
    enum Stage { FREE, REACH, TAP, WAIT, DONE } stage_ = FREE;
    unsigned long long since_ = 0, last_ = 0;
    double full_ = 1.4;
    double angle_ = 0, before_[2] = {0, 0}, sign_ = 1;
    bool was_[2] = {false, false}, seated_ = false;
    int taps_ = 0;
};
