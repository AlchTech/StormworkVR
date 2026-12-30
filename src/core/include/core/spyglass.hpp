// Regarder dans des jumelles : on les leve devant ses yeux, l'oculaire se ferme sur l'image, et l'on voit de pres. Comme des vraies : 7 fois,
// un champ rond de 50 degres, le reste noir. Le stick les regle de 3 a 12 fois. L'iris se ferme avant de grossir et se rouvre apres : le monde
// ne fonce jamais sur le joueur. Calcul pur, repere de la tete au repos.
#pragma once
#include "core/camera_math.hpp"
#include <algorithm>
#include <cmath>

class Spyglass {
public:
    static constexpr double USUAL = 7, LEAST = 3, MOST = 12;
    static constexpr double FIELD = 0.47;                         // tangente du demi-champ vu dans l'oculaire
    static constexpr double RAISED = 0.21, LOWERED = 0.27;        // metres entre leur milieu et celui des yeux ; un casque empeche d'approcher la manette davantage
    struct Input {
        bool held = false;                                        // une main les tient
        cam::Vec3 middle, axis;                                   // leur milieu ; vers ou elles pointent
        cam::Vec3 eyes, ahead;                                    // milieu des yeux, sens du regard
        bool pressed = false;                                     // gachette tenue : regarder dedans sans les lever
        double stick = 0, now = 0;                                // le stick droit, de bas en haut
    };
    void update(const Input& in) {
        const double dt = (std::min)(0.05, (std::max)(0.0, in.now - last_));
        last_ = in.now;
        const cam::Vec3 off{in.middle.x - in.eyes.x, in.middle.y - in.eyes.y, in.middle.z - in.eyes.z};
        raised_ = in.held && (in.pressed || (cam::length(off) < (raised_ ? LOWERED : RAISED) && cam::dot(in.axis, in.ahead) > (raised_ ? 0.5 : 0.7)));
        look_ = (std::max)(0.0, (std::min)(1.0, look_ + (raised_ ? dt : -dt) / 0.24));
        if (raised_ && std::abs(in.stick) > 0.3) power_ = (std::max)(LEAST, (std::min)(MOST, power_ * std::exp(in.stick * dt * 1.2)));
    }
    bool raised() const { return raised_; }
    bool looking() const { return look_ > 0.5; }                  // l'image est celle de l'oculaire
    double power() const { return looking() ? power_ : 1; }
    double iris() const { return look_ > 0.5 ? FIELD * (2 * look_ - 1) : 1.8 * (1 - 2 * look_); }  // tangente du bord noir
    bool masks() const { return look_ > 0; }
    cam::Fov narrowed(cam::Fov f) const { const double k = 1 / power(); return {f.left * k, f.right * k, f.down * k, f.up * k}; }
private:
    double look_ = 0, power_ = USUAL, last_ = 0;
    bool raised_ = false;
};
