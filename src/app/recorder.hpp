// La boite noire : trente fois par seconde, ou etaient le corps, la vue, le bateau et les mains, ce que le joueur demandait, et qui a
// pousse le corps. Un defaut vecu au casque se lit ensuite dans ses chiffres (tests/parcours.py), au lieu de se deviner.
// Reste sur ce PC, a cote du mod ; les cinq dernieres parties sont gardees.
#pragma once
#include "core/camera_math.hpp"
#include <cstdio>
#include <string>

class Recorder {
public:
    struct Sample {
        double when = 0;
        int posture = 0, author = 0, hands = 0, buttons = 0;  // hands : 1 et 2, main accrochee ; buttons : voir l'entete du fichier
        bool menu = false;
        float stick[4] = {};
        cam::Vec3 body, speed, base, eyes, lead, head, under;  // monde, sauf lead et head : repere de la tete au repos
        double yaw = 0, boat_yaw = 0;                         // cap de la vue au repos ; cap de ce qui nous porte
        unsigned key = 0;
        cam::Vec3 pull;                                       // de combien la main qui tient s'est eloignee de sa prise
        cam::Vec3 kept;                                       // vitesse du corps avant d'etre poussee : ce que le jeu en a garde
        double look = 0, gaze = 0;                            // cap de la tete, et du regard du personnage, dans le monde
        int seen = 0;                                         // 1 et 2 : main gauche, droite, vue par le casque ; 4 : corps dessine par le jeu ; 8 : tablette ; 16 et 32 : main gauche, droite, perdue de vue mais encore montree
        const char* mark = "";                                // essais : le nom de l'etape
    };
    explicit Recorder(std::wstring folder) : folder_(std::move(folder)) {}
    ~Recorder() { if (file_) std::fclose(file_); }
    void add(const Sample& s);
private:
    static constexpr double EVERY = 0.030;
    static constexpr long MOST = 80'000'000;                  // octets : environ trois heures
    static constexpr int KEPT = 5;
    bool open();
    std::wstring folder_;
    FILE* file_ = nullptr;
    bool refused_ = false;
    double last_ = -1;
    long lines_ = 0;
    std::string mark_;
};
