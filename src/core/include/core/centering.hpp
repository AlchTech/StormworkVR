// Garder le personnage sous le casque. Le joueur derive dans sa piece (48 cm en huit minutes, partie du 29/12) et met rarement le casque a sa
// vraie hauteur (13 cm d'ecart) : sans cela, il se voyait penche et les genoux plies. On ne corrige qu'en marchant au stick, ou cela ne se
// voit pas : le personnage fait le chemin, la vue ne saute jamais. A un poste, tout de suite : le jeu y deplace deja la vue. Calcul pur, repere
// de la tete au repos.
#pragma once
#include "core/camera_math.hpp"
#include "core/posture.hpp"
#include <algorithm>
#include <cmath>

class Centering {
public:
    static constexpr double HURRIES = 0.15, RISES = 0.06;         // metres par seconde : a plat, en hauteur
    static constexpr double CROUCHES = 0.25;                      // plus bas que cela, il se baisse pour de bon
    struct Input {
        cam::Vec3 off;                                            // de combien le cou est loin de sa place debout, sans le reglage de hauteur
        double turned = 0;                                        // cap du buste
        Posture posture = Posture::UNKNOWN;
        bool walking = false, low = false, blocked = false;       // stick pousse ; bouton « se baisser » ; la vue devance deja trop le corps
        double now = 0;
    };
    struct Output { cam::Vec3 shift; bool jump = false; };        // deplacer l'origine d'autant ; jump : s'y placer d'un coup, cap compris
    Output update(const Input& in) {
        const double dt = (std::min)(0.1, (std::max)(0.0, in.now - last_));
        last_ = in.now;
        Output out;
        const bool sits = in.posture == Posture::SEATED && was_ != Posture::SEATED && was_ != Posture::UNKNOWN;
        if (in.posture != Posture::UNKNOWN) was_ = in.posture;
        if (sits) {
            rising_ = false;
            return {{in.off.x, std::abs(in.off.y) < CROUCHES ? in.off.y : 0, in.off.z}, true};
        }
        if (in.posture == Posture::SEATED) {                      // il s'est assis lui aussi, ou releve : le suivre s'il y reste
            if (std::abs(in.off.y - steady_) > 0.03) steady_ = in.off.y, since_ = in.now;
            // Se pencher vers un instrument baisse aussi la tete, mais l'avance : cela ne compte pas.
            const double away = cam::length(in.off);
            const bool sat = std::abs(in.off.y) > 0.20 || (std::abs(in.off.y) > 0.06 && std::hypot(in.off.x, in.off.z) < 0.08);
            rising_ = rising_ ? away > 0.01 && in.now - since_ > 0 : sat && in.now - since_ > 3;
            if (rising_) out.shift = cam::scale(in.off, (std::min)(1.0, 0.15 * dt / away)), steady_ -= out.shift.y;
            return out;
        }
        since_ = in.now, steady_ = in.off.y;
        if (in.posture != Posture::FREE || !in.walking) { rising_ = false; return out; }
        rising_ = !in.low && std::abs(in.off.y) < CROUCHES && std::abs(in.off.y) > (rising_ ? 0.01 : 0.04);
        if (rising_) out.shift.y = held(in.off.y, RISES * dt);
        const double away = std::hypot(in.off.x, in.off.z);
        joins_ = away > (joins_ ? 0.02 : 0.06);
        if (joins_ && !in.blocked) { const double k = (std::min)(away, HURRIES * dt) / away; out.shift.x = in.off.x * k, out.shift.z = in.off.z * k; }
        return out;
    }
private:
    static double held(double v, double most) { return (std::max)(-most, (std::min)(most, v)); }
    double last_ = 0, since_ = 0, steady_ = 0;
    Posture was_ = Posture::UNKNOWN;
    bool rising_ = false, joins_ = false;
};
