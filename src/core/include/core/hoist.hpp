// Le corps suit les mains accrochees, comme dans Boneworks ou The Climb : elles restent sur leur prise, donc il fait le chemin inverse.
// Debout, mains sur un rebord : pousser vers le bas souleve. Dans l'eau, main sur une coque : on y reste, on se hisse, et on la longe,
// en tirant de cote ou avec le stick. Les echelles ont leur propre geste (Climb). Par rapport a ce que l'on tient. Calcul pur.
#pragma once
#include "core/camera_math.hpp"
#include <algorithm>
#include <cmath>

class Hoist {
public:
    static constexpr double START = 0.07;                 // metres sous la prise : se tenir a une rambarde ne souleve pas
    static constexpr double PULL = 7, UP = 1.6, ALONG = 1.3;  // par seconde ; metres par seconde, en hauteur et a plat
    static constexpr double SINKS = 0.3;                  // metres par seconde : dans l'eau, redescendre avec ses mains, doucement
    static constexpr double SLIDES = 0.75;                // metres par seconde : le long de la coque, stick a fond
    static constexpr double ALONE = 0.12;                 // metres : dans l'eau, une seule main ne hisse guere ; il faut les deux pour en sortir
    static constexpr double GRACE = 0.25;                 // secondes sans prise : une main apres l'autre
    struct Input {
        bool hanging[2] = {false, false};
        cam::Vec3 pull[2];       // de combien chaque main s'est eloignee de sa prise, repere de la tete au repos
        bool free = false;       // debout, en l'air ou a la nage ; hors d'une echelle, d'un siege, d'un menu
        bool afloat = false;     // a la nage, ou souleve hors de l'eau par la meme prise
        double drop = 1;         // dans l'eau : de combien la vraie main est descendue depuis qu'elle tient. La houle nous fait aussi monter et descendre devant la prise ; ce n'est pas un geste
        double above = 0;        // dans l'eau : hauteur des yeux au-dessus de la prise
        cam::Vec3 slide;         // le stick, a plat, dans ce meme repere, de 0 a 1
        cam::Vec3 off;           // paroi toute proche : sa direction vers nous, a plat ; nul s'il n'y en a pas
        cam::Vec3 body;          // vitesse du corps, par rapport a ce que l'on tient
        double now = 0;          // secondes
    };
    struct Output { bool on = false, lifts = false; cam::Vec3 speed; };  // lifts faux : la hauteur reste a la flottaison
    Output update(const Input& in) {
        const double dt = (std::min)(0.05, (std::max)(0.0, in.now - last_));
        last_ = in.now;
        cam::Vec3 pull;
        int hands = 0;
        for (int i = 0; i < 2; ++i) if (in.hanging[i]) { pull = {pull.x + in.pull[i].x, pull.y + in.pull[i].y, pull.z + in.pull[i].z}; ++hands; }
        if (hands) { pull = cam::scale(pull, 1.0 / hands); held_at_ = in.now; }
        if (!in.free || in.now - held_at_ > GRACE) on_ = lifts_ = false;
        else if (hands && pull.y < -START && !(in.afloat && in.drop < START)) on_ = lifts_ = true;
        else if (hands && in.afloat) on_ = true;
        if (!on_) { speed_ = given_ = {}; held_ = 0; return {}; }
        // A la nage, les bras ne portent que descendus ; sinon l'eau porte. Tant qu'ils le sont, ils tiennent le corps : le lacher des qu'il
        // etait monte le faisait retomber, puis remonter, un petit saut toutes les 0,7 seconde (partie du 28/12). Les premiers centimetres
        // ne comptent pas, et de moins en moins : la montee commence de zero.
        if (in.afloat && hands && in.drop < START / 2) lifts_ = false;
        const double slack = in.afloat ? START * (1 - (std::min)(1.0, (std::max)(0.0, in.drop - START) / (2 * START))) : 0;
        cam::Vec3 want{-pull.x * PULL, -(pull.y + slack) * PULL, -pull.z * PULL};
        if (in.afloat && want.y < 0) want.y = (std::max)(-SINKS, want.y);
        if (const double push = std::hypot(in.slide.x, in.slide.z); in.afloat && push > 0.2) {  // au stick, la main glisse : elle ne retient pas dans ce sens
            const double x = in.slide.x / push, z = in.slide.z / push, kept = want.x * x + want.z * z;
            want.x += in.slide.x * SLIDES - x * kept;
            want.z += in.slide.z * SLIDES - z * kept;
        }
        const double flat = std::hypot(want.x, want.z);
        if (flat > ALONG) { want.x *= ALONG / flat; want.z *= ALONG / flat; }
        want.y = (std::max)(-UP, (std::min)(UP, want.y));
        if (hands != held_) { limit_ = in.above + (held_ ? 0.02 : ALONE); held_ = hands; }  // une main lachee : l'autre retient, sans monter
        if (in.afloat && hands == 1 && want.y > 0) want.y = (std::min)(want.y, (std::max)(0.0, (limit_ - in.above) * PULL));
        if (!hands) want = {speed_.x, 0, speed_.z};        // entre deux prises : garder l'elan, ne pas retomber
        // Contre la coque : jamais vers elle, le jeu ferait glisser le corps dessous.
        if (const double into = -(want.x * in.off.x + want.z * in.off.z); into > 0) { want.x += in.off.x * into; want.z += in.off.z * into; }
        const double k = 1 - std::exp(-dt / 0.05);         // sans secousse
        speed_ = {speed_.x + (want.x - speed_.x) * k, speed_.y + (want.y - speed_.y) * k, speed_.z + (want.z - speed_.z) * k};
        // Une paroi l'arrete : le jeu vient de lui oter une partie de l'elan donne. Insister le ferait entrer dans la coque, et ressortir
        // de l'autre cote.
        const cam::Vec3 lost{given_.x - in.body.x, lifts_ ? given_.y - in.body.y : 0, given_.z - in.body.z};
        if (in.afloat) met_ = -1e9;                        // l'eau freine sans cesse : ce n'est pas un mur, et off dit deja ou est la coque
        else if (const double size = cam::length(lost); size > BLOCKED) { wall_ = cam::scale(lost, 1 / size); met_ = in.now; }
        else if (in.now - met_ < 0.25 && cam::dot(given_, wall_) > TOUCHING / 2 && cam::dot(in.body, wall_) < TOUCHING / 4) met_ = in.now;  // elle est toujours la
        if (in.now - met_ < 0.25) {
            const double excess = cam::dot(speed_, wall_) - (std::max)(0.0, cam::dot(in.body, wall_)) - TOUCHING;
            if (excess > 0) speed_ = {speed_.x - wall_.x * excess, speed_.y - wall_.y * excess, speed_.z - wall_.z * excess};
        }
        given_ = speed_;
        return {true, lifts_, speed_};
    }
private:
    static constexpr double BLOCKED = 0.35, TOUCHING = 0.12;  // metres par seconde
    bool on_ = false, lifts_ = false;
    int held_ = 0;                         // mains, a l'appel d'avant
    double limit_ = 0;                     // d'une seule main : jusqu'ou
    double last_ = 0, held_at_ = -1e9, met_ = -1e9;
    cam::Vec3 speed_, given_, wall_;
};
