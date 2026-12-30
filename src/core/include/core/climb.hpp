// Mains accrochees au decor. Dans Stormworks, on monte a une echelle en s'y accrochant (touche siege, en la visant),
// puis en avancant ou reculant. Ici : saisir un barreau ou un montant et tirer accroche, tirer vers le bas fait monter.
// Mains ouvertes, on reste accroche, car le casque perd parfois les deux mains de vue ; le stick ou le bouton X font
// descendre de l'echelle. Sur une rambarde ou un mur, rien ne se passe : le jeu dit lui-meme s'il nous tient (Posture).
// Dernier barreau a hauteur de poitrine : passer par-dessus, comme au bord d'une piscine (« pull-up target » de Meta,
// Horizon Call of the Mountain). Le jeu franchit le bord lui-meme si l'on continue d'avancer. Calcul pur.
#pragma once
#include "core/camera_math.hpp"
#include "core/posture.hpp"

class Climb {
public:
    // La vue suit la main tout de suite ; le personnage du jeu, lui, monte a sa vitesse et la rattrape. lead est l'ecart
    // entre les deux, dans le repere de la tete au repos. Sans lui, on verrait le corps bouger apres la main.
    // A plat, elle reste ou l'on etait en saisissant l'echelle : tirer vers la hanche, comme tout le monde, emportait la vue de 80 cm de
    // cote (partie du 25/12). On peut seulement se pencher un peu.
    static constexpr double EASY = 0.50, MORE = 0.45;      // metres, en hauteur : avance exacte, puis de plus en plus retenue
    static constexpr double LEAN = 0.10, ROOM = 0.50;      // metres, a plat : se pencher ; et s'ecarter au plus de la place ou le jeu nous tient
    static constexpr double GLIDES = 1.4, STARTS = 5;      // metres par seconde, et par seconde : au sommet, rejoindre le personnage au pas
    static constexpr double FASTEST = 4, FARTHEST = 2.2;   // metres par seconde : au-dela, la main n'a pas bouge, le suivi a saute ; metres du personnage, que le jeu lance de 1,5 au sommet
    static constexpr double FOOTHOLD = 0.70, BACK = 0.20;  // metres : prendre pied ; le jeu colle le nez aux barreaux, s'en tenir plus loin
    struct Input {
        bool hanging[2] = {false, false};
        // Par rapport au personnage, sans l'avance de la vue :
        cam::Vec3 pull[2];             // de combien la main s'est eloignee de sa prise
        cam::Vec3 anchor[2];           // la prise
        cam::Vec3 moved;               // de combien le personnage a bouge, sans le bateau, depuis l'appel precedent
        Posture posture = Posture::UNKNOWN;
        bool rungs = false;            // cette prise est peut-etre une echelle
        bool sure = false;             // c'en est une : la vue peut suivre la main avant meme que le jeu ait repondu
        bool edge[2] = {false, false}; // rien au-dessus de cette prise
        cam::Vec3 into[2] = {{0, 0, -1}, {0, 0, -1}};  // droit devant l'echelle, a plat
        bool aimed = false;            // le personnage regarde la prise
        bool unseen = false;           // une main tient, mais le casque ne la voit plus un instant
        bool leave = false;            // le joueur pousse le stick : s'en aller
        bool dropped = false;          // il a lui-meme presse la touche siege
        unsigned long long now = 0;
    };
    struct Output {
        bool moving = false;           // remplace le stick
        double forward = 0;            // monter (1) ou descendre (-1)
        bool ladder = false;
        bool seat_key = false;         // presser la touche « siege »
        bool over = false;             // passer par-dessus : avancer vers toward
        cam::Vec3 toward;
        cam::Vec3 lead;                // de combien montrer la vue en avance sur le personnage
        double steady = 0;             // 1 : cette avance part de la place du personnage dans la geometrie recue
        int hand = -1;                 // main qui tire
    };
    Output update(const Input& input);
    void forget() { *this = {}; }
    bool on_ladder() const { return stage_ == LADDER; }
    const cam::Vec3* going_over() const { return stage_ == OVER ? &toward_ : nullptr; }  // vers ou, pendant qu'on passe un bord
private:
    // REACH : prise fermee, on attend un effort. TAP : touche siege. SETTLE : le jeu nous place. LADDER : il nous tient.
    // OFF : ce n'est pas une echelle, attendre une autre prise. OVER : par-dessus le bord.
    enum Stage { FREE, REACH, TAP, SETTLE, LADDER, LEAVE, OFF, OVER } stage_ = FREE;
    void enter(Stage stage, unsigned long long now) { stage_ = stage; since_ = now; }
    double effort(double pull);
    void follow(const Input& input, bool any, double dt);
    void rebase(const Input& input, int hand);
    void glide(double dt);             // a plat, vers le personnage
    bool held_ = false;                // sur une echelle, d'apres le jeu ; suppose apres un appui si l'on ne sait pas
    cam::Vec3 before_;                 // avance de l'image precedente, par rapport au personnage d'aujourd'hui
    bool unseen_ = false;
    cam::Vec3 rest_;                   // a plat : l'avance qui laisse la vue ou elle etait en saisissant l'echelle
    cam::Vec3 lead_, speed_;           // speed_ : vitesse de la vue, en metres par seconde
    double steady_ = 0, left_ = 1e9;   // left_ : secondes depuis qu'on a quitte l'echelle
    unsigned long long since_ = 0, held_at_ = 0, last_ = 0;
    double tried_ = 0;                 // temps passe a pousser sans que le corps monte
    cam::Vec3 toward_, into_;
    double crossed_ = 0;               // chemin fait a plat depuis le sommet
    bool edge_ = false;                // la derniere prise etait au bord
    double mark_ = 0;                  // hauteur de la prise au dernier progres
    int taps_ = 0;
    cam::Vec3 base_[2];                // eloignement au moment ou la main a commence a tirer
    cam::Vec3 pulled_;                 // eloignement a l'image precedente
    double easing_ = 1;                // de 0 a 1 : la vue prend la vitesse de la main
    bool was_[2] = {false, false};
    int hand_ = 1, going_ = 0;
};
