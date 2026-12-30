// Debout sans rien demander, on garde sa place sur le pont. Le jeu, lui, laisse glisser son personnage : son frottement ne le retient pas
// tout a fait, 6 mm par seconde sur un bateau a 3 m/s, soit 17 cm en 30 secondes (mesure le 25/12). On releve ou se trouve un point du
// pont, vu des yeux, et l'on pousse doucement le corps des qu'il s'en ecarte ; la poussee grandit jusqu'a vaincre le frottement.
// Repere de la tete au repos, metres et secondes. Calcul pur.
#pragma once
#include "core/camera_math.hpp"
#include <algorithm>
#include <cmath>

class Stance {
public:
    static constexpr double PULLS = 40, INSISTS = 15;       // par seconde ; par seconde, par seconde : le jeu n'en garde que 1,5 %, d'ou une place reprise en deux secondes, sans osciller
    static constexpr double STRONGEST = 1.0;                // metres par seconde : tenir sur un pont qui gite
    static constexpr double GIVES_UP = 0.4;                 // secondes
    static constexpr double LOST = 0.30;                    // metres : ce n'est plus un glissement, on l'a deplace
    // quiet : debout, rien n'est demande. point : un point fixe du pont, vu des yeux ; same : le meme qu'a l'appel d'avant.
    // Rend la vitesse a ajouter au corps.
    cam::Vec3 update(bool quiet, cam::Vec3 point, bool same, double now) {
        const double dt = (std::min)(0.05, (std::max)(0.0, now - last_));
        last_ = now;
        if (!quiet) { on_ = false; return {}; }
        if (on_ && !same) place_ = {point.x + off_.x, 0, point.z + off_.z};  // un autre point du pont : l'ecart reste ce qu'il etait
        const cam::Vec3 off{place_.x - point.x, 0, place_.z - point.z};
        if (!on_ || cam::length(off) > LOST) { on_ = true; place_ = {point.x, 0, point.z}; off_ = push_ = {}; return {}; }
        // Le point du pont avance dans la vue ? C'est que le corps recule : il faut le suivre.
        const double part = 1 - std::exp(-dt / 0.10);
        off_ = {off_.x + (off.x - off_.x) * part, 0, off_.z + (off.z - off_.z) * part};
        push_ = {push_.x - off_.x * INSISTS * dt, 0, push_.z - off_.z * INSISTS * dt};
        const double size = cam::length(push_);
        if (size > STRONGEST) push_ = cam::scale(push_, STRONGEST / size);
        // Il pousse de toutes ses forces et rien ne vient : coince. C'est ici, sa place, maintenant.
        stuck_ = size > STRONGEST ? stuck_ + dt : 0;
        if (stuck_ > GIVES_UP) { place_ = {point.x, 0, point.z}; off_ = push_ = {}; stuck_ = 0; return {}; }
        return {push_.x - off_.x * PULLS, 0, push_.z - off_.z * PULLS};
    }
    bool on() const { return on_; }
private:
    bool on_ = false;
    double last_ = 0, stuck_ = 0;
    cam::Vec3 place_, off_, push_;                          // ou devait etre ce point ; de combien il s'en ecarte ; la poussee apprise
};
