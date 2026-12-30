// Une arme se tient comme une vraie : le poing sur la poignee, l'autre main sous le canon la dirige a deux mains, on vise par la mire, elle se
// cabre a chaque coup et retombe, et l'on recharge en portant les munitions contre elle. Le jeu compte les balles et tire ; ici, les gestes.
// Calcul pur, repere de la tete au repos.
#pragma once
#include "core/limb.hpp"
#include "core/moving_parts.hpp"

// Ce qu'un oeil voit de la visee d'une arme. Tout dans un meme repere ; place : l'arme.
struct Sighting {
    struct Dot { cam::Vec3 at; double radius = 0, shown = 0; bool red = false; };
    Dot dots[3];
    int count = 0;
    static Sighting through(const cam::Mat4& place, const parts::Hold& hold, const cam::Vec3& eye) {
        using namespace limb;
        Sighting out;
        const Vec3 ahead = unit(turn(place, hold.ahead));
        if (hold.wide > 0) {  // point rouge : une image a l'infini, dans l'axe du canon
            const Vec3 glass = apply(place, hold.glass), to = sub(glass, eye);
            const double along = cam::dot(to, ahead);
            if (along < 0.03) return out;
            const Vec3 at = add(eye, cam::scale(ahead, along)), off = sub(at, glass);
            const double side = std::abs(cam::dot(off, unit(turn(place, cam::cross(hold.ahead, hold.up))))) / hold.wide, high = std::abs(cam::dot(off, unit(turn(place, hold.up)))) / hold.tall;
            // Franc dans le verre. Un vrai s'eteint au bord ; mais sans crosse contre l'epaule, l'oeil trouverait rarement ces 14 mm. Autour, il
            // reste donc, pale : il dit toujours vrai, et ramene l'oeil derriere le viseur.
            const double off_glass = (std::max)(side, high), shown = off_glass < 1 ? (std::min)(1.0, 0.45 + (1 - off_glass) / 0.2) : 0.45 * (1 - (off_glass - 1) / 3);
            if (shown > 0) out.dots[out.count++] = {at, along * 0.0030, shown, true};
            return out;
        }
        // Guidon et hausse : un point devant, deux derriere, comme sur les armes de service. Vus de derriere seulement.
        const auto put = [&](Vec3 p, double least, bool red) {
            const Vec3 at = apply(place, p), to = sub(at, eye);
            const double far_ = cam::length(to), behind = cam::dot(unit(to), ahead);
            if (const double shown = (std::min)(1.0, (behind - 0.88) / 0.06); shown > 0) out.dots[out.count++] = {at, (std::max)(least, far_ * 0.0022), shown, red};
        };
        if (cam::length(hold.front) == 0) return out;
        put(hold.front, 0.0014, true);
        put(add(hold.rear, hold.aside), 0.0010, false);
        put(sub(hold.rear, hold.aside), 0.0010, false);
        return out;
    }
};

class Firearm {
public:
    static constexpr double FORE = 0.13, STAYS = 0.30;            // metres de l'autre main au garde-main : pour s'y poser ; pour en etre arrachee
    static constexpr double LOADS = 0.05, PARTS = 0.14;           // des munitions a l'arme ; et retour, avant de recharger encore
    // Vers ou elle pointe quand l'autre main tient le garde-main. place : l'arme tenue d'une seule main ; other : cette main.
    static cam::Mat4 steered(const cam::Mat4& pointing, const cam::Mat4& place, const parts::Hold& hold, const cam::Vec3& grip, const cam::Vec3& other) {
        const cam::Vec3 from = limb::unit(limb::turn(place, limb::sub(hold.fore, hold.palm))), to = limb::unit(limb::sub(other, grip)), axis = cam::cross(from, to);
        const double c = cam::dot(from, to), s = cam::length(axis);
        if (s < 1e-6 || c < 0.2) return pointing;                 // main derriere ou en travers : elle ne la dirige plus
        const double half = std::atan2(s, c) / 2, k = std::sin(half) / s;
        cam::Mat4 turned = cam::pose(axis.x * k, axis.y * k, axis.z * k, std::cos(half), {}) * limb::rotation(pointing);
        for (int l = 0; l < 3; ++l) turned.at(l, 3) = pointing.at(l, 3);
        return turned;
    }
    // id : l'arme sortie, 0 : aucune ; rounds : balles dans le chargeur, lues dans le jeu. Vrai : un coup vient de partir.
    bool fired(int id, int rounds, bool braced, double now) {
        const double dt = (std::min)(0.05, (std::max)(0.0, now - last_));
        last_ = now;
        const bool shot = id && id == id_ && rounds < rounds_ && rounds_ - rounds < 4;
        id_ = id, rounds_ = rounds;
        kick_ *= std::exp(-dt / 0.09);
        if (shot) kick_ = (std::min)(1.6, kick_ + (braced ? 0.5 : 1));
        return shot;
    }
    double climbs() const { return kick_ * 0.11; }                // radians dont elle se cabre
    double recoils() const { return kick_ * 0.018; }              // metres dont elle recule
    // near : de ses munitions, dans l'autre main, a l'arme. Vrai pendant qu'on demande au jeu de recharger.
    bool loads(bool brings, double near_, double now) {
        if (!brings || near_ > PARTS) ready_ = true;
        if (brings && ready_ && near_ < LOADS) ready_ = false, asked_ = now;
        return now - asked_ < 1.2;
    }
    void loaded() { asked_ = -9; }
private:
    int id_ = 0, rounds_ = 0;
    double kick_ = 0, last_ = 0, asked_ = -9;
    bool ready_ = true;
};
