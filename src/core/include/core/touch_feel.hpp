// Ce que la manette fait sentir quand la main rencontre le decor. Une manette ne sait que vibrer ; ce qui fait croire a une matiere,
// c'est que la vibration suive la main : sa hauteur croit avec la vitesse de glissade (relief / vitesse, comme sous un vrai doigt), sa
// force avec l'appui, et chaque arete se sent au passage. Main immobile : rien. Calcul pur.
#pragma once
#include "core/camera_math.hpp"
#include <algorithm>
#include <cmath>

class TouchFeel {
public:
    enum Matter { METAL, STONE, OBJECT };     // vehicule ; batiment, sol ; petit objet
    static constexpr double HARD = 1.6;       // metres par seconde : choc le plus fort
    static constexpr double AGAIN = 0.09;     // secondes avant un nouveau choc : une main qui tremble au contact ne crepite pas
    static constexpr double LOWEST = 45, HIGHEST = 320;  // hertz que rend une manette
    // L'eau, de 0 a 1 : la paume qui la pousse, l'eau qui file le long de la main, l'entree, la sortie ; plunge : tout le corps y tombe.
    struct Water { float push = 0, flow = 0, enters = 0, leaves = 0, plunge = 0; };
    struct Input {
        bool visible = false;
        bool blocked = false;      // une surface arrete la main affichee
        bool holding = false;      // fermee sur une prise fixe : plus rien ne glisse
        cam::Vec3 real;            // main suivie, repere de la tete au repos
        double stopped = 0;        // metres entre l'objet tenu et la main
        double pressed = 0;        // metres dont la vraie main depasse la surface
        unsigned surface = 0;      // ce qu'elle touche ; 0 : rien
        cam::Vec3 on, normal;      // la main affichee, et la surface, dans le repere de cet objet : le bateau peut avancer
        Matter matter = METAL;
        Water water;
        double now = 0;            // secondes
    };
    struct Output { float force = 0; float hertz = 0; float lasts = 0.02f; };  // hertz 0 : au choix de la manette ; lasts : secondes
    Output update(const Input& in) {
        const double dt = in.now - last_;
        last_ = in.now;
        Output out;
        if (!in.visible || dt <= 0 || dt > 0.1) { known_ = false; glide_ = 0; was_blocked_ = in.blocked; was_stopped_ = in.stopped > BUMP; store(in); return out; }
        const cam::Vec3 real{(in.real.x - real_.x) / dt, (in.real.y - real_.y) / dt, (in.real.z - real_.z) / dt};
        speed_ = known_ ? speed_ + (cam::length(real) - speed_) * (1 - std::exp(-dt / 0.03)) : cam::length(real);
        const Grain& grain = GRAINS[in.matter];
        const auto knock = [&](double gain) {
            if (in.now - knocked_ < AGAIN) return;
            knocked_ = in.now;
            const double hit = (std::min)(1.0, speed_ / HARD);
            out = {float((std::min)(1.0, gain * (0.12 + 0.88 * hit))), float(grain.ring), float(0.012 + 0.020 * hit)};
        };
        const bool rubs = in.blocked && !in.holding && in.surface;
        const double slid = rubs && was_blocked_ && in.surface == surface_ ? cam::length({in.on.x - on_.x, in.on.y - on_.y, in.on.z - on_.z}) : 0;
        glide_ += ((slid < 0.2 ? slid / dt : 0) - glide_) * (1 - std::exp(-dt / 0.025));
        if (!rubs) glide_ = 0;
        // L'eau gronde bas, jamais regulierement : des remous, plus aigus quand elle file, plus forts quand la paume la pousse.
        const Water& w = in.water;
        if (w.push > 0.03f || w.flow > 0.06f) {
            swirl_ = swirl_ * 0.75 + 0.25 * noise();
            const double strength = (0.13 * w.flow + 0.72 * w.push) * (1 + 0.9 * swirl_);
            out = {float((std::max)(0.0, (std::min)(0.9, strength))), float(LOWEST + 65 * w.flow + 18 * swirl_), float(dt * 1.6)};
        }
        if (w.plunge > 0.05f) out = {float((std::min)(1.0, 1.1 * w.plunge * (1 + 0.3 * swirl_))), float(LOWEST + 20 * w.plunge), float(dt * 1.6)};
        if (w.enters > 0.08f) out = {0.25f + 0.70f * w.enters, 70, 0.045f};     // la surface claque sous la main
        else if (w.leaves > 0.08f) out = {0.10f + 0.25f * w.leaves, 150, 0.060f};  // l'eau ruisselle
        if (glide_ > SLOWEST) {
            const double press = 0.55 + 0.45 * (std::min)(1.0, in.pressed / 0.05), quick = (std::min)(1.0, glide_ / 0.7), begun = (std::min)(1.0, (glide_ - SLOWEST) / 0.03);
            wander_ = wander_ * 0.6 + 0.4 * noise();  // aucune matiere n'est parfaitement reguliere
            out = {float(grain.rough * begun * press * (0.55 + 0.45 * quick) * (1 + grain.uneven * wander_)), float((std::max)(LOWEST, (std::min)(HIGHEST, glide_ / grain.spacing * (1 + 0.15 * wander_)))), float(dt * 1.6)};
            // Une arete, un joint, un barreau : la surface change d'orientation sous la main.
            const double turned = in.surface == surface_ && cam::length(normal_) > 0.5 ? 1 - cam::dot(in.normal, normal_) : 0;
            if (turned > 0.03 && in.now - ridge_ > 0.035) { ridge_ = in.now; out = {float((std::min)(0.95, (0.30 + 0.9 * (std::min)(1.0, turned)) * press * (0.6 + 0.4 * quick))), float(grain.ring), 0.014f}; }
        }
        if (in.blocked && !was_blocked_) knock(1);
        if (in.stopped > BUMP && !was_stopped_) knock(0.9);
        was_blocked_ = in.blocked;
        was_stopped_ = in.stopped > (was_stopped_ ? BUMP / 2 : BUMP);
        store(in);
        return out;
    }
private:
    // spacing : metres entre deux bosses ; rough : leur force ; uneven : leur irregularite ; ring : hauteur du choc, en hertz.
    struct Grain { double spacing, rough, uneven, ring; };
    static constexpr Grain GRAINS[] = {{0.0022, 0.30, 0.10, 230}, {0.0045, 0.50, 0.45, 110}, {0.0030, 0.36, 0.20, 160}};
    static constexpr double BUMP = 0.05;
    static constexpr double SLOWEST = 0.045;  // m/s : le roulis glisse deja de 0,03 m/s sous une main posee, qui ne doit rien sentir
    double swirl_ = 0;
    double noise() { seed_ = seed_ * 1664525u + 1013904223u; return (seed_ >> 16) / 32768.0 - 1; }
    void store(const Input& in) { real_ = in.real; on_ = in.on; normal_ = in.normal; surface_ = in.surface; known_ = in.visible; }
    bool known_ = false, was_blocked_ = false, was_stopped_ = false;
    double last_ = -1, speed_ = 0, glide_ = 0, knocked_ = -1, ridge_ = -1, wander_ = 0;
    unsigned surface_ = 0, seed_ = 1;
    cam::Vec3 real_, on_, normal_;
};
