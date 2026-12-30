// Monter a bord : mains sur un bord, tirer vers le bas, et le corps passe par-dessus. Le jeu ne le sait pas faire : depuis l'eau, il
// glissait sous la coque. Depuis l'eau il faut les deux mains, et se hisser soi-meme (Hoist) jusqu'a la poitrine au-dessus du bord ; avant,
// une main et 22 cm de traction suffisaient, et le corps montait seul de deux metres (partie du 25/12). Les jambes suivent alors : tout
// droit, a distance de la paroi, puis en avant au ras du bord. Comme le retablissement de Horizon Call of the Mountain. Calcul pur.
#pragma once
#include "core/camera_math.hpp"
#include <algorithm>
#include <cmath>

class Aboard {
public:
    static constexpr double EYES = 1.42;       // metres des pieds aux yeux du personnage
    static constexpr double PULLED = 0.22;     // metres dont les mains ont baisse sous leur prise : c'est voulu
    static constexpr double HIGH = 0.55;       // debout, il faut aussi que le bord soit deja plus bas que la poitrine
    static constexpr double CHEST = 0.40;      // depuis l'eau : metres du bord sous les yeux, la poitrine est passee
    static constexpr double RISE = 1.3, CROSS = 1.2, INSIDE = 0.55, AWAY = 0.34;  // m/s ; metres au-dela du bord ; metres du corps a la paroi
    static constexpr double CROSSES = 1.5;    // secondes, au plus : une cabine juste derriere nous arrete
    static constexpr double LANDS = 0.20;      // metres au-dela du bord : la pesanteur nous pose
    struct Input {
        bool hanging = false;                  // une main au moins tient le bord
        int hands = 0;                         // combien
        cam::Vec3 pull;                        // de combien elle s'en est eloignee
        double drop = 0;                       // de combien la main a baisse depuis la prise ; dans l'eau, le corps monte avec elle et pull reste petit
        double aside = 0;                      // et de combien elle est allee de cote depuis
        bool afloat = false;                   // dans l'eau ou en l'air ; sinon debout
        bool allowed = false;                  // ni echelle, ni siege, ni menu
        bool leave = false;                    // stick en arriere ou bouton : renoncer
        cam::Vec3 edge;                        // le bord, par rapport aux yeux : la prise, ou le plancher juste derriere s'il est plus haut
        bool seen = false;                     // il est connu a cette image
        cam::Vec3 body;                        // vitesse du corps, par rapport au bateau
        double now = 0;                        // secondes ; tout est dans le repere de la tete au repos
    };
    struct Output { bool on = false; cam::Vec3 speed; bool lifts = true; };  // lifts faux : la hauteur est au jeu
    Output update(const Input& in) {
        const double dt = (std::min)(0.05, (std::max)(0.0, in.now - last_));
        last_ = in.now;
        if (in.seen) edge_ = in.edge;
        else edge_ = {edge_.x - in.body.x * dt, edge_.y - in.body.y * dt, edge_.z - in.body.z * dt};  // cache un instant : c'est nous qui bougeons
        if (!in.allowed || in.leave) { stage_ = NONE; return {}; }
        if (stage_ == NONE) {
            const double flat = std::hypot(in.edge.x, in.edge.z);
            const bool pulled = in.pull.y < -PULLED || (in.afloat && in.drop > PULLED && in.drop > in.aside);  // vers le bas, pas le long de la coque
            const bool raised = in.afloat ? in.hands >= 2 && in.edge.y < -CHEST : in.edge.y < -HIGH;
            if (!in.hanging || !in.seen || !pulled || flat < 0.05 || flat > 1.2 || !raised) return {};
            into_ = {in.edge.x / flat, 0, in.edge.z / flat};
            stage_ = UP;
            since_ = stopped_ = in.now;
            best_ = -1e9;
            speed_ = in.afloat ? in.body : cam::Vec3{};   // il montait deja : ne pas l'arreter ; mais le jeu, en sortant de l'eau, le pousse a 3 m/s
            speed_.y = (std::min)(RISE, speed_.y);
        }
        const double below = edge_.y + EYES, reached = edge_.x * into_.x + edge_.z * into_.z;  // pieds sous le bord ; bord encore devant
        if (-below > best_ + 0.02 || (stage_ == OVER && reached < nearest_ - 0.02)) { best_ = (std::max)(best_, -below); nearest_ = reached; stopped_ = in.now; }
        if (in.now - since_ > 5 || in.now - stopped_ > 0.8) { stage_ = NONE; return {}; }  // un toit, un garde-corps : ne pas insister
        cam::Vec3 want;
        if (stage_ == UP) {
            want.y = (std::min)(RISE, (std::max)(0.35, (below + 0.12) * 5));
            const double back = (std::max)(-0.8, (std::min)(0.3, (reached - AWAY) * 4));   // la coque s'evase : rester devant
            want.x = into_.x * back;
            want.z = into_.z * back;
            if (below < -0.02) { stage_ = OVER; over_at_ = in.now; nearest_ = reached; stopped_ = in.now; }
        }
        if (stage_ == OVER) {
            want = {into_.x * CROSS, (std::max)(-1.0, (std::min)(0.8, (below + 0.04) * 6)), into_.z * CROSS};
            if (reached < -INSIDE || in.now - over_at_ > CROSSES) { stage_ = NONE; return {true, {}, false}; }
        }
        const double k = 1 - std::exp(-dt / 0.09);
        speed_ = {speed_.x + (want.x - speed_.x) * k, speed_.y + (want.y - speed_.y) * k, speed_.z + (want.z - speed_.z) * k};
        return {true, speed_, stage_ == UP || reached > -LANDS};
    }
    bool on() const { return stage_ != NONE; }
private:
    enum { NONE, UP, OVER } stage_ = NONE;
    double last_ = 0, since_ = 0, stopped_ = 0, over_at_ = 0, best_ = 0, nearest_ = 0;
    cam::Vec3 edge_, into_, speed_;
};
