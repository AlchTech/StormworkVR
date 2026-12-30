// Le seul endroit ou se decide la vitesse donnee au corps du personnage. Les gestes (monter a bord, se tenir, sauter, nager, marcher) font
// chacun une demande, par rapport a ce qui nous porte ; une seule est suivie, et elle reste dans les limites d'un corps humain.
// Repere de la tete au repos, metres par seconde. Calcul pur.
#pragma once
#include "core/camera_math.hpp"
#include <algorithm>
#include <cmath>

class BodyMotor {
public:
    enum Author { NOBODY, STAND, WALK, SWIM, JUMP, HANG, ABOARD, AUTHORS };    // du moins au plus prioritaire
    struct Wish {
        bool on = false;
        cam::Vec3 speed;                                                // par rapport a ce qui nous porte
        bool lifts = true;                                              // faux : la hauteur reste au jeu (pesanteur, flottaison)
    };
    struct Output { Author author = NOBODY; cam::Vec3 speed; bool lifts = false; };  // dans le monde ; lifts : compenser la pesanteur
    // A plat, vers le haut, vers le bas.
    struct Limits { double flat, up, down; };
    static constexpr double TICK = 1 / 60.0;                            // secondes : un calcul du jeu
    static constexpr Limits LIMITS[AUTHORS] = {{0, 0, 0}, {2.2, 0, 0}, {5.2, 0, 0}, {2.6, 2.6, 2.6}, {4.6, 3.2, 6}, {1.3, 1.6, 1.6}, {1.5, 1.7, 1.0}};

    // base : vitesse de ce qui nous porte ; body : celle du corps, d'apres le jeu.
    Output update(const Wish (&wishes)[AUTHORS], cam::Vec3 base, cam::Vec3 body, double dt) {
        // Entre deux images, l'eau ou l'air du jeu reprend une part de l'elan du bateau : la lui rendre, sinon on glisse le long du bord.
        const double pace = std::hypot(base.x, base.z);
        if (last_.author <= STAND || pace < 0.3) slip_ = 0;
        else {
            const double lost = ((last_.speed.x - body.x) * base.x + (last_.speed.z - body.z) * base.z) / pace;
            if (dt > 0.001) slip_ += ((std::max)(0.0, (std::min)(0.3 * pace, lost * TICK / dt)) - slip_) * (1 - std::exp(-dt / 0.06));  // ce qu'un calcul du jeu en reprend
        }
        last_ = choose(wishes, base, body);
        if (last_.author >= JUMP && pace >= 0.3) { last_.speed.x += base.x / pace * slip_; last_.speed.z += base.z / pace * slip_; }
        return last_;
    }
private:
    static Output choose(const Wish (&wishes)[AUTHORS], cam::Vec3 base, cam::Vec3 body) {
        for (int a = AUTHORS - 1; a > NOBODY; --a) {
            if (!wishes[a].on) continue;
            cam::Vec3 v = wishes[a].speed;
            if (!std::isfinite(v.x + v.y + v.z + base.x + base.y + base.z)) return {};
            const double flat = std::hypot(v.x, v.z);
            if (flat > LIMITS[a].flat) { v.x *= LIMITS[a].flat / flat; v.z *= LIMITS[a].flat / flat; }
            v.y = (std::max)(-LIMITS[a].down, (std::min)(LIMITS[a].up, v.y));
            return {Author(a), {base.x + v.x, wishes[a].lifts ? base.y + v.y : body.y, base.z + v.z}, wishes[a].lifts};
        }
        return {};
    }
    Output last_;
    double slip_ = 0;
};
