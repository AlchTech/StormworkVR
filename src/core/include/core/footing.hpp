// De combien ce qui nous porte (pont d'un bateau, plancher d'un vehicule) a tourne depuis l'image precedente, et de combien la vue a
// avance dessus. On suit l'objet sous les pieds : sur la terre ferme, il ne tourne pas. Calcul pur.
#pragma once
#include "core/solid.hpp"
#include <cmath>
#include <vector>

class Footing {
public:
    // Ou chercher le sol, dans le repere de la tete au repos.
    static constexpr double FEET = 1.35, REACH = 0.45;
    double turned(const std::vector<solid::Thing>& things) {
        double angle = 0;
        const solid::Thing* kept = nullptr;
        if (key_) {
            const solid::Thing* same = nullptr;
            double nearest = 3;  // metres entre deux images : un bateau rapide, pas son jumeau d'a cote
            for (const solid::Thing& t : things) if (t.key == key_) if (const double d = std::hypot(std::remainder(t.at[0] - at_[0], 1000), std::remainder(t.at[1] - at_[1], 1000), std::remainder(t.at[2] - at_[2], 1000)); d < nearest) { nearest = d; same = &t; }
            if (same) angle = std::remainder(same->heading - heading_, 6.283185307179586);
            kept = same;
            if (std::abs(angle) > 0.3) angle = 0;
            if (same) {
                // D'apres la geometrie dessinee, et non les vitesses : a 15 m/s, une milliseconde d'erreur ferait glisser les pieds de 1,5 cm.
                const cam::Mat4 way = same->place * cam::rigid_inverse(place_);
                const cam::Vec3 by{-way.at(0, 1) * -FEET - way.at(0, 3), 0, -way.at(2, 1) * -FEET - way.at(2, 3)};  // du point du sol sous la vue
                if (std::hypot(by.x, by.z) < 0.5) slid_ = {by, std::atan2(way.at(0, 2), way.at(2, 2))};
                const cam::Vec3 step{std::remainder(same->at[0] - at_[0], 1000), std::remainder(same->at[1] - at_[1], 1000), std::remainder(same->at[2] - at_[2], 1000)};
                drift_ = {drift_.x + (step.x - drift_.x) * 0.25, drift_.y + (step.y - drift_.y) * 0.25, drift_.z + (step.z - drift_.z) * 0.25};
            }
        }
        const solid::Touch under = solid::touch(things, {0, -FEET, 0}, REACH);
        // En plein saut, rien sous les pieds : c'est toujours le meme pont, et il tourne encore.
        if (!under.on && kept && ++apart_ < 90) { keep(*kept); return angle; }
        if (!under.on) slid_ = {};
        apart_ = 0;
        key_ = 0;
        if (under.on && !under.loose) for (const solid::Thing& t : things) if (t.key == under.key && t.at[0] == under.at[0] && t.at[2] == under.at[2]) { key_ = t.key; keep(t); break; }
        return angle;
    }
    struct Slid { cam::Vec3 by; double spun = 0; };  // de combien la vue a avance sur le sol, a plat, et de combien il a tourne ; repere de la tete au repos
    const Slid& slid() const { return slid_; }
    cam::Vec3 drift() const { return drift_; }  // son deplacement par image, dans le monde
    bool found() const { return key_ != 0; }
    cam::Vec3 place() const { return {at_[0], at_[1], at_[2]}; }  // ou il est dans le monde
    double heading() const { return heading_; }
private:
    void keep(const solid::Thing& t) { heading_ = t.heading; place_ = t.place; for (int i = 0; i < 3; ++i) at_[i] = t.at[i]; }
    cam::Vec3 drift_;
    Slid slid_;
    cam::Mat4 place_;
    unsigned key_ = 0;
    int apart_ = 0;              // images depuis qu'on l'a quitte
    double heading_ = 0, at_[3] = {};
};
