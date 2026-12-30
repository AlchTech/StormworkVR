// Marcher comme une vraie personne. Dans Stormworks, le stick est tout ou rien : 5 m/s, atteints en 0,2 s, ou 1 m/s avec
// sa touche « marcher », sans touche d'origine (mesures ; voir game/game_keys). On alterne donc les deux pour tenir la
// vitesse voulue, et la vue avance d'un pas regulier pendant que le personnage va et vient de quelques centimetres
// autour d'elle. Calcul pur.
//   Stride  : le stick donne une vitesse, avec un depart et un arret progressifs.
//   Footfall : la vue, en avance ou en retard sur le personnage (la ou le jeu calcule sa camera, donc sans retard).
//   Gait    : les touches qui ramenent le personnage sous la vue.
#pragma once
#include "core/camera_math.hpp"
#include <algorithm>
#include <cmath>

class Stride {
public:
    static constexpr double UNSEEN = 0.07;  // secondes entre une touche et son effet visible (mesure)
    static constexpr double STILL = 0.15;  // un stick au repos n'est jamais tout a fait a zero : sans cela, on derive tout seul
    struct Step { double x = 0, y = 0; };
    static Step shape(double x, double y) {
        const double push = std::hypot(x, y), k = push > STILL ? (std::min)(1.0, (push - STILL) / (0.95 - STILL)) / push : 0;
        return {x * k, y * k};
    }
    // speed : m/s, stick a fond. Rend la vitesse voulue, x a droite et y devant.
    Step update(double x, double y, double speed, double dt) {
        const Step wished = shape(x, y);
        const double tau = std::hypot(wished.x, wished.y) * speed >= std::hypot(now_.x, now_.y) ? 0.16 : 0.10, part = 1 - std::exp(-dt / tau);
        now_ = {now_.x + (wished.x * speed - now_.x) * part, now_.y + (wished.y * speed - now_.y) * part};
        if (wished.x == 0 && wished.y == 0 && std::hypot(now_.x, now_.y) < 0.05) now_ = {};
        last_ = (last_ + 1) % 16;
        past_[last_] = {now_, dt};
        return now_;
    }
    // La vitesse a donner a la vue : celle que le personnage ne prendra a l'ecran que maintenant. Ils partent et s'arretent ensemble.
    Step shown() const {
        double age = 0;
        for (int i = 0; i < 16; ++i) { const auto& p = past_[(last_ + 16 - i) % 16]; if ((age += p.dt) >= UNSEEN || p.dt == 0) return p.step; }
        return past_[(last_ + 1) % 16].step;
    }
    void stop() { *this = {}; }
private:
    Step now_;
    struct { Step step; double dt = 0; } past_[16];
    int last_ = 0;
};

class Footfall {
public:
    static constexpr double MOST = 0.09, HELD = 0.03, YIELDS = 0.12;  // metres : 3 a 4 en marchant ; arrete par un banc, revenir vers lui, a cette vitesse par seconde, au lieu de le faire au moment ou l'on lache le stick
    static constexpr double WAITS = 0.8;  // secondes : stick lache, la vue reste ou elle est et le corps la rejoint (BodyMoves) ; ensuite seulement, l'inverse
    // speed : vitesse voulue par rapport au sol ; ground : vitesse de ce sol (bateau). A plat, dans le monde, en m/s.
    // tied : il ne marche pas, il nage ou se tient. La vue reste sur lui : 20 cm d'avance la separaient des mains, et le faisaient osciller.
    void want(bool on, cam::Vec3 speed, cam::Vec3 ground, bool tied = false) { on_ = on && !tied; if (on_) walked_ = last_; speed_ = speed; ground_ = ground; tied_ = tied; }
    // eyes : yeux du personnage. Rend de combien deplacer la vue.
    cam::Vec3 shift(cam::Vec3 eyes, double now) {
        const double dt = now - last_;
        if (dt < 0.002) return ahead_;
        const cam::Vec3 step{std::remainder(eyes.x - eyes_.x, 1000), 0, std::remainder(eyes.z - eyes_.z, 1000)};
        last_ = now;
        eyes_ = eyes;
        if (dt > 0.25 || cam::length(step) > 0.5) { return_ = {}; return ahead_ = {}; }
        if (tied_) { return_ = {}; return ahead_ = cam::scale(ahead_, std::exp(-dt / 0.12)); }
        if (!on_ && cam::length(ahead_) < 0.0002 && cam::length(return_) < 0.02) { return_ = {}; return ahead_ = {}; }
        // Revenir vers lui sans a-coup : par un changement de vitesse progressif, plus ferme quand la vue s'en eloigne.
        const double away = cam::length(ahead_) / MOST, pull = !on_ && now - walked_ < WAITS ? 0 : (on_ ? 0.8 : 2.4) + 4 * away * away * away, part = 1 - std::exp(-dt / 0.10);
        return_ = {return_.x + (-pull * ahead_.x - return_.x) * part, 0, return_.z + (-pull * ahead_.z - return_.z) * part};
        ahead_ = {ahead_.x + (speed_.x + ground_.x + return_.x) * dt - step.x, 0, ahead_.z + (speed_.z + ground_.z + return_.z) * dt - step.z};
        // Contre un mur, il n'avance plus : la vue ralentit, puis s'arrete avec lui.
        const double size = cam::length(ahead_);
        limit_ = size > limit_ ? (std::max)(HELD, limit_ - YIELDS * dt) : (std::min)(MOST, limit_ + YIELDS * dt);
        if (size > limit_) ahead_ = cam::scale(ahead_, limit_ / size);
        return ahead_;
    }
    cam::Vec3 ahead() const { return ahead_; }
    void lend(cam::Vec3 by) { ahead_ = {ahead_.x + by.x, 0, ahead_.z + by.z}; }  // le joueur s'est deplace dans sa piece : au personnage de faire ce chemin
private:
    bool on_ = false, tied_ = false;
    cam::Vec3 speed_, ground_, eyes_, ahead_, return_;  // return_ : vitesse de retour vers le personnage
    double last_ = -1, walked_ = -1e9, limit_ = MOST;
};

class Gait {
public:
    // Ce que tiennent les touches : a droite et devant, -1, 0 ou 1 ; slow : la touche « marcher » du jeu avec.
    struct Order { int x = 0, y = 0; bool slow = false; };
    // Dans le repere du personnage. ahead : de combien la vue le devance ; wished : vitesse voulue. can_walk : le jeu a une
    // touche pour marcher. Il ne s'arrete alors plus entre deux appuis : il passe du pas a la course et retour.
    Order push(Stride::Step ahead, Stride::Step wished, double dt, bool can_walk) {
        const double want = std::hypot(wished.x, wished.y), part = want > MOVES ? 1 / want : 0;
        // Il reste derriere ou devant la vue malgre nos ordres : c'est qu'il repond autrement que prevu, on l'apprend.
        slack_ = want <= MOVES || !can_walk ? 0 : (std::max)(-0.10, (std::min)(0.25, slack_ + (ahead.x * wished.x + ahead.y * wished.y) * part * LEARNS * dt));
        const double x = across_.lateness(ahead.x, wished.x) + slack_ * wished.x * part, y = along_.lateness(ahead.y, wished.y) + slack_ * wished.y * part;
        const bool hurry = !can_walk || (want > MOVES && (x * wished.x + y * wished.y) * part > (want > WALK ? CENTRED : FAR_BEHIND));
        since_ += dt;
        if (hurry != hurry_ && (since_ > (hurry_ ? PRESS : RELEASE) || !can_walk)) { hurry_ = hurry; since_ = 0; }
        const double run = hurry_ ? RUN : WALK, starts = can_walk ? 0 : CENTRED;
        // Plus vite que le pas : la touche de la direction reste tenue, seule la course va et vient.
        const double held = can_walk && want > WALK ? want * 0.6 : 99;
        return {across_.push(x, wished.x, dt, run, starts, held), along_.push(y, wished.y, dt, run, starts, held), !hurry_ && want > MOVES};
    }
    void stop() { *this = {}; }
private:
    // Mesures dans le jeu : ses deux vitesses, son elan, et le temps entre une touche et son effet visible. PRESS, RELEASE :
    // un appui plus bref passe inapercu. CENTRED : la moitie du chemin d'un appui, pour aller et venir autour de la vue.
    static constexpr double RUN = 5.0, WALK = 1.0, MOMENTUM = 0.10, UNSEEN = Stride::UNSEEN, PRESS = 0.045, RELEASE = 0.030;
    static constexpr double MOVES = 0.05, CENTRED = 0.05, FAR_BEHIND = 0.15, LEARNS = 1.0;
    struct Axis {
        double speed = 0, since = 1;           // la vitesse qu'il aura ; secondes depuis le dernier changement
        int pressed = 0;
        struct { double speed = 0, dt = 0; } past[16];  // les ordres recents, que l'image ne montre pas encore
        int last = 0;
        // De combien il sera en retard si l'on relache tout maintenant.
        double lateness(double ahead, double wished) const {
            double moved = 0, left = UNSEEN;
            for (int i = 0; i < 16 && left > 0; ++i) { const auto& p = past[(last + 16 - i) % 16]; const double t = (std::min)(left, p.dt); moved += p.speed * t; left -= p.dt; }
            return ahead + wished * UNSEEN - moved + (wished - speed) * MOMENTUM;
        }
        int push(double late, double wished, double dt, double run, double starts, double held) {
            const int way = wished > 0 ? 1 : -1;
            since += dt;
            const int next = std::abs(wished) > MOVES && (std::abs(wished) > held || late * way > starts) ? way : 0;
            if (next != pressed && (since > (pressed ? PRESS : RELEASE) || std::abs(wished) <= MOVES)) { pressed = next; since = 0; }
            speed += (run * pressed - speed) * (1 - std::exp(-dt / MOMENTUM));
            last = (last + 1) % 16;
            past[last] = {speed, dt};
            return pressed;
        }
    } across_, along_;
    bool hurry_ = false;
    double since_ = 1, slack_ = 0;
};
