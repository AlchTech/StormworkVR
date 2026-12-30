// Quelle vitesse donner a un objet porte pour qu'il rejoigne la main et la suive ? Calcul pur.
#pragma once
#include "core/camera_math.hpp"
#include <algorithm>
#include <cmath>

class CarryForce {
public:
    static constexpr double PULL = 11, FASTEST = 7, SPINS = 14;  // par seconde ; metres et radians par seconde
    static constexpr double WEIGHT = 9.81 / 60;                  // ce que la pesanteur lui reprend a chaque calcul du jeu
    struct Output { cam::Vec3 speed, spin; double gap = 0; };    // repere de la tete au repos ; gap : metres jusqu'a la main
    // wanted : ou la main le veut ; real : ou il est ; dt : secondes depuis l'image d'avant.
    Output follow(const cam::Mat4& wanted, const cam::Mat4& real, double dt) {
        const cam::Vec3 to{wanted.at(0, 3), wanted.at(1, 3), wanted.at(2, 3)}, from{real.at(0, 3), real.at(1, 3), real.at(2, 3)};
        if (known_ && dt > 0.001 && dt < 0.1) {
            const double k = 1 - std::exp(-dt / 0.04);  // vitesse de la main, tremblement ote
            hand_ = {hand_.x + ((to.x - last_.x) / dt - hand_.x) * k, hand_.y + ((to.y - last_.y) / dt - hand_.y) * k, hand_.z + ((to.z - last_.z) / dt - hand_.z) * k};
            hand_ = limit(hand_, FASTEST);
        }
        last_ = to;
        known_ = true;
        const cam::Vec3 gap{to.x - from.x, to.y - from.y, to.z - from.z};
        Output out;
        out.gap = cam::length(gap);
        const cam::Vec3 pull = limit(cam::scale(gap, PULL), FASTEST);
        out.speed = limit({hand_.x + pull.x, hand_.y + pull.y, hand_.z + pull.z}, FASTEST);
        // Rotation qui reste a faire, autour de quel axe et de combien.
        const cam::Mat4 turn = wanted * cam::rigid_inverse(real);
        const cam::Vec3 axis{turn.at(2, 1) - turn.at(1, 2), turn.at(0, 2) - turn.at(2, 0), turn.at(1, 0) - turn.at(0, 1)};
        const double sine = cam::length(axis) / 2, angle = std::atan2(sine, (turn.at(0, 0) + turn.at(1, 1) + turn.at(2, 2) - 1) / 2);
        if (sine > 1e-6) out.spin = limit(cam::scale(axis, angle * PULL / (2 * sine)), SPINS);
        return out;
    }
    cam::Vec3 thrown() const { return known_ ? hand_ : cam::Vec3{}; }  // au lacher : l'elan de la main
    void forget() { *this = {}; }
private:
    static cam::Vec3 limit(cam::Vec3 v, double most) { const double size = cam::length(v); return size > most ? cam::scale(v, most / size) : v; }
    cam::Vec3 last_, hand_;
    bool known_ = false;
};
