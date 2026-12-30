// A quelle vitesse va ce qui nous porte, ou ce que l'on tient : quai, pont de bateau. Tous les gestes du corps se calculent par rapport
// a lui ; ils ne connaissent pas le bateau. Avant, chacun l'estimait de son cote, et une montee a bord a projete le joueur a 3,4 m/s :
// la vitesse du corps de maintenant y etait melee a la place du bord d'il y a deux images. Ici, tout vient de la meme image.
// Dans le monde, en metres par seconde du jeu (voir beat). Calcul pur.
#pragma once
#include "core/beat.hpp"
#include "core/camera_math.hpp"
#include <cmath>

class Support {
public:
    static constexpr double SMOOTH = 0.12, STANDS = 0.5, TRUSTED = 4, AGREES = 1.5;  // secondes, secondes, secondes, metres par seconde
    static constexpr double FASTEST = 90;                                            // metres par seconde : au-dela, ce n'est plus le meme objet
    // Debout sans bouger : le corps a exactement la vitesse de son pont, d'apres la physique du jeu.
    void stand(cam::Vec3 body, double now) {
        const double dt = now - stood_at_, k = dt > 0 && dt < STANDS ? 1 - std::exp(-dt / SMOOTH) : 1;
        stood_ = toward(stood_, body, k);
        stood_at_ = now;
    }
    // Sinon, un point fixe de l'objet, dans le monde, a l'instant de l'image ou il a ete dessine. same : le meme point qu'a l'appel d'avant.
    void ride(cam::Vec3 point, double when, bool same) {
        const double dt = (when - rode_at_) * beat::FAST;  // en temps du jeu, comme toute vitesse qu'on lui ecrit
        if (dt <= 0.001 && same) return;
        const cam::Vec3 v{std::remainder(point.x - point_.x, 1000) / dt, (point.y - point_.y) / dt, std::remainder(point.z - point_.z, 1000) / dt};  // le jeu recentre son monde
        if (dt > 0.5 || cam::length(v) > FASTEST) seen_ = 0;
        else if (same) {  // une autre prise : la vitesse connue reste bonne, l'image suivante la confirmera
            rode_ = toward(rode_, v, seen_ ? 1 - std::exp(-dt / SMOOTH) : 1); ++seen_; }
        point_ = point;
        rode_at_ = when;
    }
    cam::Vec3 speed(double now) const {
        const bool rides = seen_ > 0 && now - rode_at_ < 0.5;
        // En marchant ou en l'air : a plat, la mesure de la physique, plus sure, tant que l'image ne la contredit pas ; en hauteur, la
        // houle change sans cesse le pont de vitesse, donc l'image.
        if (now - stood_at_ < TRUSTED && (!rides || std::hypot(rode_.x - stood_.x, rode_.z - stood_.z) < AGREES)) return {stood_.x, rides && now - stood_at_ > 0.05 ? rode_.y : stood_.y, stood_.z};
        return rides ? rode_ : cam::Vec3{};
    }
    void leave() { stood_at_ = -1e9; }  // on a quitte ce pont
private:
    static cam::Vec3 toward(cam::Vec3 a, cam::Vec3 b, double k) { return {a.x + (b.x - a.x) * k, a.y + (b.y - a.y) * k, a.z + (b.z - a.z) * k}; }
    cam::Vec3 stood_, rode_, point_;
    double stood_at_ = -1e9, rode_at_ = -1e9;
    int seen_ = 0;
};
