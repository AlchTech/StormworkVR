// Ou le personnage regarde. Le jeu choisit l'objet dans l'axe de sa camera : on l'oriente vers le point que la main
// touche ou tient, ou la ou pointe un equipement, sans bouger la vue du joueur. Sinon il regarde comme la tete : le
// jeu ne dessine pas certains objets que son personnage ne regarde pas.
// Calcul pur : recoit l'etat du jeu et des mains, rend les commandes a envoyer.
#pragma once
#include "core/climb.hpp"
#include "core/grasp.hpp"
#include "core/hand.hpp"
#include "core/helm.hpp"
#include "core/log.hpp"
#include "core/stride.hpp"
#include <string>
#include <vector>

// Correspondance souris -> rotation. La sensibilite depend des reglages du joueur, et le retard de
// la cadence d'images : les deux sont identifies en continu, en comparant commandes et rotations.
class MouseAxis {
public:
    // Compare la rotation vue depuis l'image precedente aux commandes envoyees.
    void observe(double angle);
    int command(double error, double strength);  // unites de souris pour reduire l'ecart
    void restart(double angle);
    double gain() const { return gain_; }
    int delay() const { return lag_; }
    bool learned() const { return learned_; }
private:
    static constexpr int LAGS = 8;
    double gain_ = 0.0050;       // radians par unite de souris ; partir haut : lent d'abord, jamais instable
    int lag_ = 3;                // images entre la commande et son effet
    bool learned_ = false;
    int age_ = 0;
    double sent_[LAGS] = {};     // dernieres commandes, la plus recente en premier
    double last_ = 0, rest_ = 0, seen_ = 0;
    struct Sums { double moves = 0, n = 0, x = 0, y = 0, xx = 0, xy = 0, yy = 0; } sums_[LAGS];  // memoire d'une seconde environ
};

class Aiming {
public:
    struct Input {
        hand::Pair hands;               // repere de la tete au repos
        cam::Mat4 head;                 // idem
        const cam::GameCamera* player = nullptr;  // camera du personnage, si connue
        cam::Vec3 player_eyes;          // d'ou part son viseur, dans le repere de la tete au repos
        cam::Vec3 lead;                 // avance de la vue dans l'image d'ou vient la geometrie
        cam::Vec3 moved;                // de combien le personnage a bouge, sans le bateau, entre les deux dernieres geometries
        bool steep = false;             // fortement penchee : avion, chavirage
        bool in_menu = false;
        bool jolted = false;            // la fenetre vient de changer de taille : le regard du personnage saute, et ce n'est pas notre fait
        bool hold_view = false;         // fenetre ouverte par un pave numerique : garder la vue ou elle est
        std::vector<parts::Visible> around;  // poignees et boutons a portee
        const std::vector<solid::Thing>* things = nullptr;  // vraie geometrie autour des mains
        const Grasp::Movable* movable = nullptr;  // objets que l'on sait porter par leur corps physique
        const places::Map* world = nullptr;  // interrupteurs et echelles du monde
        bool carrying[2] = {false, false};   // le jeu porte l'objet pris par cette main
        bool missed[2] = {false, false};     // il ne l'a pas voulu, ou il l'a perdu
        cam::Vec3 carried_at[2];             // ou il le tient
        double pushed[2] = {0, 0};           // de combien la vraie main depasse la surface qui l'arrete
        bool armed[2] = {false, false};      // equipement dans cette main : il pointe ou elle pointe
        bool shoots = false;                 // une arme : sa ligne de mire porte loin, meme si le canon frole un obstacle
        bool sky = false;                    // regarder en l'air : rien a y prendre (telecommande)
        bool racks[2] = {false, false};      // cette main apporte un equipement a son support : son doigt n'y actionne rien (essai du 29/12)
        const cam::Vec3* store = nullptr;    // un support ou ranger l'equipement sorti : le viser, et l'actionner
        int storing = 1;                     // de cette main
        double carried = 0;                  // de combien le bateau qui nous porte a tourne depuis l'image precedente
        double snap = 0, turn_speed = 1;     // stick droit : radians par cran (0 : rotation fluide), vitesse
        double walk_speed = 1.8;             // m/s, stick gauche a fond
        Posture posture = Posture::UNKNOWN;  // d'apres le jeu : debout, assis, a l'echelle
        bool can_walk = false;               // le jeu a une touche pour marcher, pas seulement courir
        cam::Vec3 walk_ahead;                // de combien la vue devance le personnage qui marche, dans le monde
        unsigned long long now = 0;     // millisecondes
    };
    struct Output {
        bool active = false;            // la main pointe un equipement : montrer son rayon
        int hand = 1;
        double distance = 1.5;          // de la main au decor, le long de son rayon
        int look_x = 0, look_y = 0;     // mouvement de souris a envoyer au jeu
        float move_x = 0, move_y = 0;   // stick gauche, corrige de l'ecart entre regard et corps
        bool slow = false;              // la touche « marcher » avec
        bool walking = false;           // la vue avance d'un pas regulier : voir Footfall
        cam::Vec3 walk;                 // a cette vitesse, dans le monde
        bool grab[2] = {false, false};  // actionner l'objet tenu
        bool took[2] = {false, false};  // cette main vient de prendre un equipement
        bool closed[2] = {false, false};
        bool loose[2] = {false, false}; // cette main tient un objet du decor
        bool bodily[2] = {false, false};  // et le porte par son corps physique
        int passed = -1;                // cette main vient de le prendre a l'autre
        double should_move[2] = {0, 0}; // de combien le jeu a du le deplacer depuis la prise, en metres
        solid::Touch taken[2];          // cet objet, si la geometrie est connue
        bool climbing = false;             // une echelle est en jeu : saisie, montee, ou bord passe
        bool hanging[2] = {false, false};  // accrochee au decor : echelle, rambarde
        cam::Vec3 pull[2];              // et de combien la vraie main s'en est eloignee
        bool held[2] = {false, false};  // fermee sur quelque chose
        int part[2] = {0, 0};           // et si c'est une piece connue, laquelle
        bool wrapped[2] = {false, false};  // main refermee sur un objet : prise a montrer et doigts
        cam::Mat4 shown_grip[2];
        enfold::Bends bends[2];
        cam::Mat4 settle[2];            // petit objet : sa place dans la main
        solid::Thing in_hand[2];        // ce petit objet, la ou la main le montre
        cam::Vec3 lead;                 // montrer la vue en avance sur le personnage : echelle
        double lead_steady = 0;         // voir ViewLead
        bool on_ladder = false;
        bool crouch = false;            // rester baisse (Crouch)
        bool seat_key = false;          // s'accrocher a l'echelle, la lacher, ou prendre la barre
        bool turning_key[2] = {false, false};  // cle tournee : le jeu attend qu'on la garde ainsi
        const places::Switch* place[2] = {nullptr, nullptr};  // interrupteur du monde a portee de cette main
        bool at_helm = false;           // le personnage est a la barre
        bool steering = false;          // et une main la tient
        bool flying = false;            // ou tient un manche
        bool in_seat = false;           // assis : le jeu retourne alors l'axe avant-arriere des manettes, pas celui du clavier
        bool cockpit = false;           // ce poste a un manche : le stick droit donne palonnier et gaz
        bool by_keys = false;           // diriger au clavier, dont le sens est toujours le meme
        float pedals = 0, throttle = 0; // les deux autres axes d'un siege : palonnier, gaz
        bool fire = false;              // et sa gachette
        bool second = false;            // second usage de l'objet sorti : recharger
        bool touching[2] = {false, false};  // main ouverte au contact d'un objet a saisir
        bool contact = false;           // la main active touche ou tient un objet
        float pulse[2] = {0, 0};        // vibrations
        std::vector<parts::Motion> motions;  // pieces a montrer deplacees
        bool anchored = false;          // garder la vue sur le cap anchor (radians, 0 = +z)
        double anchor = 0;
    };
    Output update(const Input& input, Log log);
    void stop();

    // Points a mesurer dans la profondeur de l'image, dans le repere de la tete au repos.
    std::vector<cam::Vec3> samples() const;
    // clearance : pour chaque point, distance entre l'oeil et le decor moins distance au point (>0 : libre).
    void measured(const std::vector<cam::Vec3>& points, const std::vector<double>& clearance);
    double distance() const { return hit_; }
    double sensitivity() const { return yaw_axis_.gain(); }
    std::string describe() const;  // etat pour le diagnostic

private:
    Grasp grasps_[2] = {Grasp(true), Grasp(false)};
    std::vector<solid::Thing> offered_[2];  // le decor, plus ce que tient l'autre main
    bool sent_[2] = {false, false};  // touche « actionner » envoyee
    unsigned long long sent_at_[2] = {0, 0};
    unsigned long long store_since_ = 0, stored_at_ = 0;  // on vise un support ; on vient de l'actionner
    bool lifting_[2] = {false, false};  // appui termine : le jeu tient l'objet, s'il l'a voulu
    cam::Vec3 lifted_from_[2];          // direction du regard a ce moment
    cam::Vec3 ray_from_, ray_way_{0, 0, -1};  // rayon de la main active
    bool ray_known_ = false;
    double hit_ = 1.5;
    int active_hand_ = 1;
    double reach_ = 1;              // distance de la prise
    bool anchored_ = false;         // vue du joueur : cap fixe dans le monde, tourne par le stick droit
    double anchor_ = 0;
    bool snapped_ = false;          // cran deja tourne : attendre le retour du stick
    unsigned long long last_tick_ = 0, hand_seen_ = 0;
    MouseAxis yaw_axis_, pitch_axis_;
    double error_yaw_ = 0, error_pitch_ = 0;  // ecart restant entre la visee du jeu et la main
    Climb climb_;
    Stride stride_;
    Helm helm_;
    int wheel_ = 0;                 // barre tenue en dernier
    cam::Vec3 eyes_at_helm_;
    bool seated_ = false, told_ = false;  // told_ : le jeu a deja dit une posture
    bool cockpit_ = false;               // assis a un poste qui a un manche
    unsigned long long returned_at_ = 0;  // la vue vient d'etre reprise (menu ferme) : la remettre dans l'axe du siege
    bool running_ = false;
    Gait gait_;
    cam::Vec3 told_target_, told_eyes_;  // pour le journal
    double stuck_ = 0;                  // secondes a pousser le stick sans que le corps bouge : il est assis quelque part
    unsigned long long seated_at_ = 0, sat_at_ = 0;  // vu pour la derniere fois a ce poste ; et depuis quand il est pris
    void steer(const Input& input, bool aimed, Output& result);
    const char* obstacle_ = "";     // ce qui empeche de viser a la main, note au journal
};
