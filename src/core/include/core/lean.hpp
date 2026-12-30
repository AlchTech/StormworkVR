// Vers ou est le haut quand on est assis : celui du siege, qui penche avec le bateau. Garder l'horizon droit ferait balancer
// tout le cockpit autour du joueur, de 15 cm dans la houle. Debout, le personnage reste droit et la vue aussi. Calcul pur.
#pragma once
#include "core/camera_math.hpp"
#include <algorithm>
#include <cmath>

class Lean {
public:
    static constexpr double AHEAD = 0.012;  // secondes : le corps lu devance l'image de trois quarts de calcul en moyenne
    static constexpr double EASES = 0.35;   // secondes pour passer de l'un a l'autre
    // up : haut du corps, tel que lu ; seated : assis, et la vue doit pencher ; now : secondes.
    cam::Vec3 update(cam::Vec3 up, bool seated, double now) {
        const double dt = now - last_;
        last_ = now;
        if (dt > 0.5 || dt < 0) { smooth_ = up; rate_ = {}; share_ = seated ? 1 : 0; }
        else if (dt > 0) {
            // Suivre sans trembler ni prendre de retard : sa pente, et la vitesse a laquelle elle change.
            const cam::Vec3 guess{smooth_.x + rate_.x * dt, 0, smooth_.z + rate_.z * dt}, off{up.x - guess.x, 0, up.z - guess.z};
            const double a = 1 - std::exp(-dt / 0.04), b = a * a / (2 - a);
            smooth_ = {guess.x + a * off.x, 0, guess.z + a * off.z};
            rate_ = {rate_.x + b * off.x / dt, 0, rate_.z + b * off.z / dt};
            if (std::hypot(off.x, off.z) > 0.10) { smooth_ = up; rate_ = {}; }  // assis ou releve : elle change d'un coup, la part l'adoucit
            share_ += (std::max)(-dt / EASES, (std::min)(dt / EASES, (seated ? 1 : 0) - share_));
        }
        if (!seated && share_ > 0) { smooth_ = seated_; rate_ = {}; } else seated_ = smooth_;  // se relever : partir de la derniere pente du siege
        const double k = share_ * share_ * (3 - 2 * share_), x = (smooth_.x - rate_.x * AHEAD) * k, z = (smooth_.z - rate_.z * AHEAD) * k;
        return {x, std::sqrt((std::max)(0.05, 1 - x * x - z * z)), z};
    }
private:
    double last_ = -1e9, share_ = 0;
    cam::Vec3 smooth_, rate_, seated_;
};
