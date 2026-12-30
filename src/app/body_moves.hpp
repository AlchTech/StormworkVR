// Tout ce qui agit sur le corps du personnage : se tenir a une coque, monter a bord, sauter, nager, venir sous la vue. Chaque geste est
// un calcul pur de core ; ici on leur donne ce qu'ils doivent savoir, BodyMotor choisit, et une seule vitesse est ecrite dans le jeu.
#pragma once
#include "core/aboard.hpp"
#include "core/aiming.hpp"
#include "core/body_motor.hpp"
#include "core/camera_source.hpp"
#include "core/hoist.hpp"
#include "core/jump.hpp"
#include "core/log.hpp"
#include "core/solid.hpp"
#include "core/stance.hpp"
#include "core/support.hpp"
#include "core/swim.hpp"
#include "core/touch_feel.hpp"
#include <vector>

class BodyMoves {
public:
    struct Input {
        CameraSource::Standing standing;
        cam::Mat4 head;                                   // repere de la tete au repos, comme tout ce qui suit
        struct Hand { bool visible = false; cam::Vec3 at, palm; } hands[2];  // les vraies mains, meme si le decor arrete celles qu'on montre
        cam::Vec3 stick;                                  // marche demandee, a plat, de 0 a 1
        cam::Vec3 walk;                                   // vitesse de marche voulue, dans le monde
        cam::Vec3 ahead;                                  // de combien la vue devance le corps, dans le monde
        const std::vector<solid::Wall>* walls = nullptr;  // parois autour du corps
        bool walking = false, menu = false;
        bool jump = false, leave = false;                 // boutons tenus : sauter ; renoncer a monter
        bool low = false;                                 // il veut rester baisse
        double kick_ahead = 0, kick_aside = 0, rise = 0;  // a la nage : le stick, de -1 a 1 ; et les boutons, 1 monter, -1 descendre
        bool sprint = false;
        bool recoils = true;                              // essais : faux, pousser sans rien rendre au bateau, pour revoir le defaut du 25/12
        bool idle = false;                                // essais : ne toucher a rien, pour voir ce que fait le jeu
    };
    void update(const Input& in, const std::vector<solid::Thing>& things, const Aiming::Output& aimed, Log log);
    BodyMotor::Author author() const { return author_; }
    // Coince sous quelque chose : par ou marcher pour se relever, repere de la tete au repos ; nul : rien a faire.
    cam::Vec3 homeward() const { return jammed_since_ > 0 && before_ - jammed_since_ > 0.35 && cam::length(strayed_) > 0.06 ? off_deck(cam::scale(strayed_, -1)) : cam::Vec3{}; }
    bool owns() const { return author_ >= BodyMotor::HANG; }  // les touches de marche ne doivent pas s'en meler
    const cam::Vec3* edge() const { return ledge_.known ? &ledge_.point : nullptr; }  // la prise : garder sa geometrie sous la main
    bool submerged() const { return under_; }             // la tete est sous l'eau
    const TouchFeel::Water& water(int hand) const { return water_[hand]; }  // ce qu'elle sent de l'eau
    cam::Vec3 kept() const { return body_; }              // vitesse du corps juste avant de la changer
    cam::Vec3 base() const { return base_; }              // vitesse de ce qui nous porte, dans le monde
    cam::Vec3 under() const { return ride_.world; }       // le point suivi sur lui, dans le monde
    const cam::Vec3* foothold() const { return ride_.known ? &ride_.point : nullptr; }  // et ou garder sa geometrie, meme en plein saut
    unsigned key() const { return ride_.key; }
    // Le corps, vu des yeux : son rayon, et ce qui l'arrete ou se monte, en metres au-dessus des pieds.
    static constexpr double RADIUS = 0.30, STEP = 0.50, SOLES = 0.68;  // SOLES : du milieu du corps aux pieds
    static constexpr double TREAD = 0.30, CLAMBERS = 0.6;              // plus haut qu'une marche, un boudin s'enjambe a cette vitesse, en metres par seconde
private:
    struct Point { bool known = false; unsigned key = 0; cam::Vec3 local, point; cam::Mat4 place; cam::Vec3 at; };  // une prise, dans le repere de son objet, et ou elle est ; place et at : l'objet, vu de la tete et dans le monde
    static bool find(const std::vector<solid::Thing>& things, Point& p, bool anywhere);
    void carried_by(const Input& in, const std::vector<solid::Thing>& things);
    void follow_deck(bool same, double now);
    cam::Vec3 on_deck(cam::Vec3 rest) const;              // du repere de la tete a celui du pont, a plat, et retour
    cam::Vec3 off_deck(cam::Vec3 deck) const;
    void tell(const Input& in, const Aiming::Output& aimed, Log log);

    Support support_;
    Aboard aboard_;
    Hoist hoist_;
    Jump jump_;
    Swim swim_;
    Stance stance_;
    BodyMotor motor_;
    BodyMotor::Author author_ = BodyMotor::NOBODY;
    Point ledge_;
    struct Ride : Point { cam::Vec3 world; bool same = false; } ride_;  // same : le meme point qu'a l'image d'avant
    // Le pont : de combien il a tourne depuis le debut, l'axe de l'objet suivi qui le dit, et la derniere fois qu'il a bouge.
    struct Deck { double turned = 0, heading = 0, moved_at = -1e9; int axis = 0; cam::Vec3 at; } deck_;
    struct Grip { bool on = false, wet = false; cam::Vec3 local, from; } grips_[2];  // ou etait la main en prenant
    bool under_ = false;
    TouchFeel::Water water_[2];
    cam::Vec3 base_, body_;
    bool sure_ = false;                                   // base_ : lue dans la physique du jeu
    double before_ = 0;                                   // l'image d'avant
    cam::Vec3 strayed_;                                   // baisse : le chemin fait sur le pont depuis qu'il tenait debout
    double low_at_ = -1e9;                                // derniere fois que le jeu le disait baisse
    double jammed_since_ = 0;                             // il veut se relever, et le jeu ne trouve pas la place
    double walked_at_ = -1e9;                             // dernier pas demande
    double moved_at_ = -1e9;                              // derniere fois qu'on a voulu bouger
    struct { bool on = false; double since = 0, from = 0, top = 0; cam::Vec3 start, local; } leap_;  // le saut en cours, pour le mesurer : le point du pont, vu des yeux
    double asked_ = -1, traced_ = 0;
    struct { bool on = false, told = false; double since = 0; cam::Vec3 view, body, local; } quiet_;  // rien n'est demande : tout devrait rester immobile
    bool wet_ = false;
    double drop_ = 0;                                     // de combien la main qui tient est descendue, pour le journal
};
