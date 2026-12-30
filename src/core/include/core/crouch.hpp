// Se baisser au bouton : un appui et l'on reste baisse, un autre et l'on se releve. Sauter, nager, grimper ou s'asseoir relevent aussi.
// Le bouton qui vient de servir dans un menu doit d'abord etre relache. Calcul pur.
#pragma once
#include "core/posture.hpp"

class Crouch {
public:
    // playing : pas de menu ouvert ; il se releve pendant ce temps, et se baisse de nouveau ensuite.
    bool update(bool pressed, bool playing, bool jumps, Posture posture) {
        if (!playing) { ready_ = false; return false; }
        if (!pressed) ready_ = true;
        else if (ready_) { ready_ = false; low_ = !low_; }
        if (jumps || (posture != Posture::FREE && posture != Posture::AIRBORNE && posture != Posture::UNKNOWN)) low_ = false;
        return low_;
    }
private:
    bool low_ = false, ready_ = false;
};
