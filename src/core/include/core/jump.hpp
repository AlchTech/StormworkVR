// Sauter comme une personne. Le jeu lance son personnage a 4,9 m/s : 1,3 m de haut, une seconde en l'air. Un adulte en fait 40 cm et
// six dixiemes de seconde (normes de detente verticale : 31 a 50 cm). Des que le jeu a saute, on ramene l'elan a cette hauteur ; et
// en l'air on garde la vitesse du bateau, sinon a 15 m/s il s'en va sous nos pieds. Par rapport a ce qui nous porte. Calcul pur.
#pragma once
#include "core/camera_math.hpp"
#include "core/posture.hpp"
#include <algorithm>
#include <cmath>

class Jump {
public:
    static constexpr double HIGH = 0.41, WEIGHT = 9.81;       // metres ; metres par seconde, par seconde
    static constexpr double ASKED = 0.35, LONGEST = 1.2;      // secondes : entre le bouton lache et l'envol ; en l'air
    static constexpr double LEAVES = 2.5;                     // metres par seconde : seul un saut nous souleve ainsi, la houle non
    static constexpr double STEERS = 2.0;                     // metres par seconde, par seconde : ce que le stick change en l'air
    static constexpr double LANDS = 0.9;                      // metres par seconde : le corps ne tombe plus comme prevu, il a touche
    struct Input {
        double now = 0;
        bool pressed = false;                                 // le bouton est tenu
        Posture posture = Posture::UNKNOWN;
        cam::Vec3 body;                                       // vitesse du corps, par rapport a ce qui nous porte
        double height = 0;                                    // hauteur du corps
        double lift = 0;                                      // vitesse verticale de ce qui nous porte : la houle
        cam::Vec3 walk;                                       // vitesse de marche voulue, stick compris
    };
    struct Output { bool on = false; cam::Vec3 speed; };
    Output update(const Input& in) {
        const double dt = (std::min)(0.05, (std::max)(0.0, in.now - last_));
        last_ = in.now;
        // Bouton garde, le jeu attend d'avoir pied pour sauter : compter depuis le dernier instant ou on le tient. Compte depuis l'appui, un saut
        // au bord d'un boudin partait trop tard, a 1,16 m de haut, et passait par-dessus bord (30/12).
        if (!on_ && in.pressed && in.posture == Posture::FREE && in.body.y < LEAVES) { asked_ = in.now; from_ = in.height; }
        if (!on_) {
            from_ += in.lift * dt;
            if (in.now - asked_ > ASKED || in.body.y < LEAVES) return {};
            asked_ = -1e9;
            on_ = true;
            since_ = in.now;
            roofed_ = false;
            up_ = rises(in);
            flat_ = {in.walk.x, 0, in.walk.z};
        } else {
            from_ += in.lift * dt;
            up_ -= WEIGHT * dt;
            const bool touched = (in.now - since_ > 0.15 && in.posture != Posture::AIRBORNE) || (up_ < -0.5 && in.body.y > up_ + LANDS);  // le jeu met un instant a le dire en l'air
            if (touched || in.now - since_ > LONGEST) { on_ = false; return {}; }
            if (up_ > 0.4 && in.body.y < up_ - LANDS) { up_ = (std::max)(0.0, in.body.y); roofed_ = true; }  // un plafond
            else if (up_ > 0.4 && !roofed_) up_ = rises(in);
            const cam::Vec3 change{in.walk.x - flat_.x, 0, in.walk.z - flat_.z};
            if (const double size = cam::length(change); size > 1e-6) { const double k = (std::min)(1.0, STEERS * dt / size); flat_ = {flat_.x + change.x * k, 0, flat_.z + change.z * k}; }
        }
        return {true, {flat_.x, up_, flat_.z}};
    }
    bool on() const { return on_; }
private:
    // L'elan qu'il faut pour finir a HIGH, d'ou il en est : le jeu a deja monte de 8 cm par calcul avant qu'on le voie, un ou trois selon
    // l'image. Le refaire a chaque image donne toujours le meme saut.
    double rises(const Input& in) const { return std::sqrt(2 * WEIGHT * (std::max)(0.002, HIGH - (std::max)(0.0, in.height - from_))); }
    bool on_ = false, roofed_ = false;
    double last_ = 0, asked_ = -1e9, since_ = 0, from_ = 0, up_ = 0;
    cam::Vec3 flat_;
};
