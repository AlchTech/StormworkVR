// Nager et plonger, au stick ou avec les bras. Au stick, on nage ou l'on regarde, a la meme allure en surface et sous l'eau ; un regard a peu
// pres droit reste a sa profondeur, et deux boutons font descendre et remonter sans lever la tete. Avec les bras : la main est une pale, l'eau
// la repousse selon le carre de la vitesse a laquelle sa paume la heurte ; sur la tranche, elle fend l'eau. Sous l'eau, rien ne nous remonte :
// on reste ou l'on s'arrete. Le jeu arrete un nageur en un dixieme de seconde : l'elan est donc garde ici. Calcul pur.
#pragma once
#include "core/camera_math.hpp"
#include <algorithm>
#include <cmath>

class Swim {
public:
    static constexpr double IDLE = 0.25;          // metres par seconde : en dessous, la main flotte
    static constexpr double BLADE = 3.4;          // elan donne par une paume qui heurte l'eau a 1 m/s, en m/s par seconde
    static constexpr double HARDEST = 14, FASTEST = 3.4;  // metres par seconde, par seconde ; metres par seconde
    static constexpr double SLOWS = 0.35, DRAGS = 0.22;   // frein de l'eau : en proportion de la vitesse, et de son carre
    static constexpr double CARRIED = 0.35;       // part de notre propre vitesse que la main sent : tout compter epuiserait un vrai joueur
    static constexpr double CRUISE = 2.4, SPRINT = 3.2, RISE = 1.7;  // m/s : stick a fond, en courant, et des boutons pour monter et descendre
    static constexpr double STARTS = 0.30, STOPS = 0.55;  // secondes : pour prendre cette allure, puis pour s'arreter quand le stick est lache
    static constexpr double LEVEL = 0.21, DIVES = 0.45;   // radians : un regard moins incline nage a plat ; en surface, il plonge au-dela
    static constexpr double DRY = -0.30, WET = -0.40;     // metres sous les yeux, en surface : main hors de l'eau, main immergee
    struct Input {
        bool in_water = false;
        bool stroking[2] = {false, false};        // main visible, qui ne tient rien
        cam::Vec3 at[2], palm[2];                 // la main, et la perpendiculaire a sa paume ; repere de la tete au repos
        cam::Vec3 look{0, 0, -1}, right{1, 0, 0};
        double kick_ahead = 0, kick_aside = 0;    // stick, de -1 a 1
        double rise = 0;                          // boutons : 1 monter, -1 descendre
        bool sprint = false;
        bool under = false;                       // la tete est sous l'eau : les mains aussi
        cam::Vec3 body;                           // vitesse du corps d'apres le jeu, meme repere
        double now = 0;                           // secondes
    };
    // Ce que chaque main sent, de 0 a 1 : la paume qui pousse, l'eau qui file le long, l'entree dans l'eau, la sortie.
    struct Feel { float push = 0, flow = 0, enters = 0, leaves = 0; };
    struct Output { cam::Vec3 add; Feel feel[2]; float plunge = 0; };  // vitesse a ajouter a celle du corps ; plunge : le corps vient de tomber a l'eau
    Output update(const Input& in) {
        Output out;
        const double dt = in.now - last_;
        last_ = in.now;
        const bool steady = dt > 0.001 && dt < 0.1;
        if (in.in_water && !was_in_) plunged_ = (std::min)(1.0, (std::max)(0.0, fell_ / 6)), plunged_at_ = in.now;
        was_in_ = in.in_water;
        fell_ = in.in_water ? 0 : -in.body.y;
        out.plunge = in.in_water ? float(plunged_ * std::exp(-(in.now - plunged_at_) / 0.18)) : 0;
        cam::Vec3 push;
        for (int i = 0; i < 2; ++i) {
            const bool follow = in.stroking[i] && known_[i] && steady;
            const cam::Vec3 gone{in.at[i].x - at_[i].x, in.at[i].y - at_[i].y, in.at[i].z - at_[i].z};
            at_[i] = in.at[i];
            known_[i] = in.stroking[i];
            if (!follow || cam::length(gone) / dt > 8) { speed_[i] = {}; wet_[i] = in.in_water && (in.under || in.at[i].y < WET); continue; }  // au-dela : suivi perdu puis retrouve
            const double k = 1 - std::exp(-dt / 0.04);
            cam::Vec3& v = speed_[i];
            v = {v.x + (gone.x / dt - v.x) * k, v.y + (gone.y / dt - v.y) * k, v.z + (gone.z / dt - v.z) * k};
            const double soaked = !in.in_water ? 0 : in.under ? 1 : (std::min)(1.0, (std::max)(0.0, (DRY - in.at[i].y) / (DRY - WET)));
            const double own = cam::length(v);
            // Elle croise la surface : un choc a l'entree, de l'eau qui ruisselle a la sortie.
            if (!wet_[i] && soaked > 0.6) { wet_[i] = true; out.feel[i].enters = float((std::min)(1.0, own / 2.0)); }
            else if (wet_[i] && soaked < 0.2) { wet_[i] = false; out.feel[i].leaves = float((std::min)(1.0, own / 2.5)); }
            if (soaked <= 0) continue;
            const cam::Vec3 through{v.x + CARRIED * swum_.x, v.y + CARRIED * swum_.y, v.z + CARRIED * swum_.z}, &palm = in.palm[i];  // l'eau, vue de la main
            const double met = cam::dot(through, palm), hits = std::abs(met), rate = cam::length({v.x + swum_.x, v.y + swum_.y, v.z + swum_.z});
            out.feel[i].flow = float(soaked * (std::min)(1.0, (std::max)(0.0, rate - 0.15) / 2.2));
            if (hits < IDLE || own < IDLE) continue;
            const double flat = std::abs(cam::dot(v, palm)) / own;                            // 1 : la paume fait face a l'eau
            const bool back = cam::dot(v, in.look) > 0 || (v.y > 0.5 * own && in.look.y > -0.4);  // la main repart devant, ou remonte (sauf pour plonger)
            const double truly = (std::max)(0.0, (std::min)(1.0, (flat - 0.75) / 0.2));       // sauf si la paume pousse vraiment
            const double grip = soaked * (back ? 0.08 + 0.92 * truly * truly : 1);            // gesticuler ne fait pas avancer
            const double force = BLADE * grip * hits * (hits - IDLE) * (met > 0 ? 1 : -1);
            push = {push.x - palm.x * force, push.y - palm.y * force, push.z - palm.z * force};
            out.feel[i].push = float((std::min)(1.0, grip * hits * hits / 2.2));
        }
        const double size = cam::length(push);
        if (size > HARDEST) push = cam::scale(push, HARDEST / size);
        if (!in.in_water || !steady) { if (!in.in_water || dt >= 0.1) swum_ = {}; return out; }
        // Le stick et les boutons donnent une allure, que le corps rejoint ; les bras s'y ajoutent.
        const cam::Vec3 asked = wanted(in);
        const bool driven = cam::length(asked) > 0.05;
        if (driven) driven_at_ = in.now;
        const double eases = driven ? 1 - std::exp(-dt / STARTS) : in.now - driven_at_ < 1.5 && !cam::length(push) ? 1 - std::exp(-dt / STOPS) : 0;
        swum_ = {swum_.x + (asked.x - swum_.x) * eases, swum_.y + (asked.y - swum_.y) * eases, swum_.z + (asked.z - swum_.z) * eases};
        const double before = cam::length(swum_), rest = driven ? 1 : 1 / (1 + (SLOWS + DRAGS * before) * dt);
        swum_ = {(swum_.x + push.x * dt) * rest, (swum_.y + push.y * dt) * rest, (swum_.z + push.z * dt) * rest};
        double speed = cam::length(swum_);
        // Sous l'eau, ou s'il plonge, la hauteur est la notre : le jeu ferait remonter le corps comme un bouchon.
        const bool holds = in.under || asked.y < -0.2;
        if (speed < 0.03) { if (holds) out.add.y = -in.body.y; return out; }
        const cam::Vec3 way = cam::scale(swum_, 1 / speed);
        const double real = cam::dot({in.body.x, holds && way.y < 0 ? swum_.y : in.body.y, in.body.z}, way);  // la flottaison n'est pas un obstacle
        if (speed > FASTEST) speed = FASTEST;
        if (real < 0.4 * speed - 0.15) speed *= std::exp(-dt / 0.08);  // une coque, un quai, le fond nous arrete : ne pas pousser dedans
        swum_ = cam::scale(way, speed);
        if (real < speed) out.add = cam::scale(way, speed - real);     // le jeu garde le reste : flottaison, vagues, stick en surface
        if (holds) out.add.y = swum_.y - in.body.y;  // meme contre une coque : sinon il remontait le long
        return out;
    }
private:
    // L'allure demandee par le stick et les boutons.
    static cam::Vec3 wanted(const Input& in) {
        const double pitch = std::asin((std::max)(-1.0, (std::min)(1.0, in.look.y))), steep = std::abs(pitch);
        double climbs = steep < LEVEL ? 0 : std::copysign((std::min)(1.5707963, (steep - LEVEL) * 1.3), pitch);
        if (!in.under && pitch > -DIVES) climbs = 0;  // en surface, on y reste tant qu'on ne regarde pas vraiment vers le fond
        const double size = std::hypot(in.right.x, in.right.z), fast = in.sprint ? SPRINT : CRUISE;
        const cam::Vec3 right = size > 0.1 ? cam::Vec3{in.right.x / size, 0, in.right.z / size} : cam::Vec3{1, 0, 0}, ahead{right.z, 0, -right.x};
        const double along = in.kick_ahead * std::cos(climbs);
        cam::Vec3 out{(ahead.x * along + right.x * in.kick_aside) * fast, in.kick_ahead * std::sin(climbs) * fast, (ahead.z * along + right.z * in.kick_aside) * fast};
        if (const double all = cam::length(out); all > fast) out = cam::scale(out, fast / all);
        if (in.rise < 0 || in.under) out.y += in.rise * RISE;
        return out;
    }
    double last_ = -1, driven_at_ = -1e9, fell_ = 0, plunged_ = 0, plunged_at_ = -1e9;
    bool known_[2] = {false, false}, wet_[2] = {false, false}, was_in_ = false;
    cam::Vec3 at_[2], speed_[2], swum_;
};
