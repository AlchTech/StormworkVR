#include "core/climb.hpp"
#include <algorithm>
#include <cmath>

double Climb::effort(double pull) {
    // Seuils differents pour partir et s'arreter : pas de tremblement. Main plus basse que sa prise : monter.
    going_ = pull < (going_ > 0 ? -0.012 : -0.035) ? 1 : pull > (going_ < 0 ? 0.012 : 0.035) ? -1 : 0;
    // Proportionnel a la traction : freiner avant d'arriver, sinon le corps va et vient.
    return going_ ? going_ * (std::max)(0.3, (std::min)(1.0, std::abs(pull) / 0.14)) : 0;
}

// Le personnage monte a 0,8 m/s au plus : si la main va plus vite, l'avance s'essouffle peu a peu au lieu de buter net.
static double stretch(double raw) { return raw <= Climb::EASY ? raw : Climb::EASY + Climb::MORE * (1 - std::exp(-(raw - Climb::EASY) / Climb::MORE)); }
static double unstretch(double shown) { return shown <= Climb::EASY ? shown : Climb::EASY - Climb::MORE * std::log(1 - (std::min)(0.99, (shown - Climb::EASY) / Climb::MORE)); }

// A plat : se pencher suit d'abord la main, puis de moins en moins, jamais plus de LEAN.
static cam::Vec3 lean(double x, double z) { const double k = 1 / (1 + std::hypot(x, z) / Climb::LEAN); return {x * k, 0, z * k}; }
static cam::Vec3 unlean(double x, double z) { const double k = 1 / (std::max)(0.05, 1 - std::hypot(x, z) / Climb::LEAN); return {x * k, 0, z * k}; }

// Une nouvelle main tire : la vue repart d'ou elle est, sans saut.
void Climb::rebase(const Input& in, int hand) {
    const cam::Vec3 raw = unlean(lead_.x - rest_.x, lead_.z - rest_.z);
    base_[hand] = {in.pull[hand].x + rest_.x + raw.x, in.pull[hand].y + unstretch(lead_.y), in.pull[hand].z + rest_.z + raw.z};
}

// Au sommet, le jeu lance le personnage a 8 m/s sur un metre et demi. La vue, elle, avance au pas jusqu'a lui.
void Climb::glide(double dt) {
    const double far_ = std::hypot(lead_.x, lead_.z), pace = (std::min)({GLIDES, std::sqrt(2 * STARTS / 2 * far_), far_ * 6});
    const cam::Vec3 want = far_ > 1e-6 ? cam::Vec3{-lead_.x / far_ * pace, 0, -lead_.z / far_ * pace} : cam::Vec3{};
    const double dx = want.x - speed_.x, dz = want.z - speed_.z, gap = std::hypot(dx, dz), k = gap > STARTS * dt ? STARTS * dt / gap : 1;
    speed_.x += dx * k;
    speed_.z += dz * k;
    lead_.x += speed_.x * dt;
    lead_.z += speed_.z * dt;
}

// La main reste sur sa prise, donc la vue fait le chemin inverse de la main, tout de suite.
void Climb::follow(const Input& in, bool any, double dt) {
    const cam::Vec3 was = before_;
    const bool climbing = stage_ == LADDER, passing = stage_ == OVER, near_it = stage_ != FREE && stage_ != OFF;
    if (climbing) {  // le jeu l'a peut-etre pris loin : revenir a portee des barreaux, sans hate
        const double x = rest_.x + into_.x * BACK, z = rest_.z + into_.z * BACK, away = std::hypot(x, z), back = away > ROOM ? (1 - ROOM / away) * (1 - std::exp(-dt / 0.6)) : 0;
        rest_ = {rest_.x - x * back, 0, rest_.z - z * back};
        for (cam::Vec3& b : base_) b = {b.x - x * back, b.y, b.z - z * back};
    }
    if (any && (climbing || (passing && lead_.y > 0) || (in.sure && near_it && !passing && stage_ != LEAVE))) {
        cam::Vec3& base = base_[hand_];
        // La main tirait deja quand le jeu nous a pris : la vue prend sa vitesse en un cinquieme de seconde, sans secousse.
        easing_ = (std::min)(1.0, easing_ + dt / 0.2);
        const double held = 1 - easing_ * easing_ * (3 - 2 * easing_);
        const cam::Vec3& now = in.pull[hand_];
        const cam::Vec3 made{now.x - in.moved.x - pulled_.x, now.y - in.moved.y - pulled_.y, now.z - in.moved.z - pulled_.z};
        // Une main perdue de vue puis retrouvee ailleurs saute : ce n'est pas un geste, la vue ne bouge pas.
        const double kept = cam::length(made) > 0.02 + FASTEST * dt ? 1 : held;
        base = {base.x + made.x * kept, base.y + made.y * kept, base.z + made.z * kept};
        const cam::Vec3 bent = lean(base.x - in.pull[hand_].x - rest_.x, base.z - in.pull[hand_].z - rest_.z);
        if (passing) { lead_.y = stretch(base.y - in.pull[hand_].y); glide(dt); }
        else lead_ = {rest_.x + bent.x, stretch(base.y - in.pull[hand_].y), rest_.z + bent.z};
        // A plat, le personnage reste ou l'echelle le tient : on peut se pencher, puis la vue revient, mais seulement pendant que la main
        // tire. Revenir tout seul, mains immobiles, se voyait : 2 cm en cinq secondes. Une main qui tremble ne tire pas.
        const double back = 1 - std::exp(-(std::min)(dt / 1.5, (std::max)(0.0, cam::length(made) - 0.004) / 0.15));
        base.x -= (lead_.x - rest_.x) * back;
        base.z -= (lead_.z - rest_.z) * back;
    } else if (in.unseen && climbing) {
        // La main continue surement son geste : la vue aussi.
        lead_ = {lead_.x + speed_.x * dt, lead_.y + speed_.y * dt, lead_.z + speed_.z * dt};
    } else {
        // Sans prise, ou en passant le sommet : la vue garde son elan, puis suit le personnage comme au bout d'un ressort
        // amorti. Tant qu'elle est au-dessus de lui sur l'echelle, elle l'attend au lieu de redescendre.
        constexpr double STIFF = 7;  // par seconde
        const auto spring = [&](double& lead, double& speed, double goal, bool wait) {
            speed += (wait ? -lead * 4 - 2 * STIFF * speed : -(lead - goal) * STIFF * STIFF - 2 * STIFF * speed) * dt;
            lead += speed * dt;
        };
        if (climbing) { spring(lead_.x, speed_.x, rest_.x, false); spring(lead_.z, speed_.z, rest_.z, false); }
        else glide(dt);
        spring(lead_.y, speed_.y, 0, lead_.y > 0 && (climbing || passing));
    }
    // Quoi qu'il arrive, la vue reste pres du personnage. Au bord, le jeu le lance a 8 m/s sur un metre et demi : y glisser.
    const auto near_him = [](double v) { return (std::max)(-FARTHEST, (std::min)(FARTHEST, v)); };
    lead_ = {near_him(lead_.x), near_him(lead_.y), near_him(lead_.z)};
    const auto calm = [](double v) { return (std::max)(-FASTEST, (std::min)(FASTEST, v)); };
    if (dt > 0) speed_ = {(lead_.x - was.x) / dt, (lead_.y - was.y) / dt, (lead_.z - was.z) / dt};
    speed_ = {calm(speed_.x), calm(speed_.y), calm(speed_.z)};
    // Quitter l'echelle en douceur, une fois la vue revenue sur le personnage.
    left_ = near_it ? 0 : left_ + dt;
    steady_ = near_it || (steady_ > 0.99 && left_ < 3 && cam::length(lead_) > 0.03) ? (std::min)(1.0, steady_ + dt / 0.15) : (std::max)(0.0, steady_ - dt / 0.6);
}

Climb::Output Climb::update(const Input& in) {
    const double dt = last_ && in.now - last_ < 100 ? double(in.now - last_) : 11;
    last_ = in.now;
    const bool known = in.posture != Posture::UNKNOWN;
    if (known) held_ = in.posture == Posture::LADDER;
    else if (in.dropped) held_ = false;
    // La vue reste ou elle est ; seul le personnage a bouge.
    if (steady_ > 0) lead_ = {lead_.x - in.moved.x, lead_.y - in.moved.y, lead_.z - in.moved.z};
    if (stage_ == FREE || stage_ == OFF) rest_ = {lead_.x, 0, lead_.z};
    else rest_ = {rest_.x - in.moved.x, 0, rest_.z - in.moved.z};
    before_ = lead_;
    // Main revue apres un trou : elle a continue son geste, donc la vue aussi pour cette image.
    if (unseen_ && !in.unseen) lead_ = {lead_.x + speed_.x * dt / 1000, lead_.y + speed_.y * dt / 1000, lead_.z + speed_.z * dt / 1000};
    unseen_ = in.unseen;
    const auto pulls = [&](int i) {
        hand_ = i;
        rebase(in, i);
        mark_ = in.anchor[i].y;
        tried_ = 0;
        pulled_ = {in.pull[i].x - in.moved.x, in.pull[i].y - in.moved.y, in.pull[i].z - in.moved.z};
    };
    for (int i = 0; i < 2; ++i) {
        if (in.hanging[i] && !was_[i]) pulls(i);  // la derniere main posee tire
        was_[i] = in.hanging[i];
    }
    const bool any = in.hanging[0] || in.hanging[1];
    if (any) held_at_ = in.now;
    if (any && !in.hanging[hand_]) pulls(1 - hand_);
    const bool gone = !any && in.now - held_at_ > 450;  // une main apres l'autre : un instant sans prise est normal
    if (any) { edge_ = in.edge[hand_]; if (cam::length(in.into[hand_]) > 0.5) into_ = in.into[hand_]; }
    const auto mount = [&] { if (any && !in.sure) { pulls(hand_); easing_ = 0; } taps_ = 0; enter(LADDER, in.now); };
    // Le jeu nous tient (bouton X, ou reste accroche) : une main qui se pose n'a rien a demander.
    if (any && held_ && in.rungs && (stage_ == FREE || stage_ == REACH || stage_ == OFF)) mount();
    follow(in, any, dt / 1000);

    const unsigned long long spent = in.now - since_;
    const cam::Vec3 at = in.anchor[hand_];
    const double pull = in.pull[hand_].y - base_[hand_].y;
    pulled_ = in.pull[hand_];  // d'ou part la prochaine image
    Output out;
    out.lead = lead_;
    out.steady = steady_;
    out.hand = any ? hand_ : -1;
    // Sur l'echelle : le dernier barreau est sous la poitrine et on tire encore, ou on vient de le lacher ; ou le jeu a deja franchi le bord.
    const bool climbing_out = stage_ == LADDER && known && !held_ && going_ > 0;
    if (stage_ == LADDER && ((edge_ && mark_ < -0.10 && (any ? at.y < -0.15 && in.pull[hand_].y < -0.05 : gone)) || climbing_out)) {
        toward_ = into_;  // et non vers la main : elle est a droite ou a gauche
        crossed_ = 0;
        enter(OVER, in.now);
    }
    switch (stage_) {
    case FREE:
        going_ = taps_ = 0;
        if (any && in.rungs) enter(REACH, in.now);
        break;
    case REACH:
        if (!any) { enter(FREE, in.now); break; }
        // Un bref serrement actionne l'objet ; ici, on tire vers le bas ou le haut, en regardant la prise.
        if (std::abs(pull) > 0.04 && (in.aimed || spent > 1000)) enter(TAP, in.now);
        break;
    case TAP:
        out.seat_key = true;
        if (spent > 120) { ++taps_; enter(SETTLE, in.now); }
        break;
    case SETTLE:
        if (known ? held_ : spent > 450) { held_ = true; mount(); }
        else if (spent > 600) enter(any && taps_ < 2 ? REACH : OFF, in.now);
        break;
    case LADDER:
        if (!held_) { enter(any ? OFF : FREE, in.now); break; }  // descendu, tombe, ou bouton X
        out.ladder = true;
        if (gone && in.leave) { enter(LEAVE, in.now); break; }
        out.moving = true;  // meme sans prise un instant : le stick ne doit pas nous decrocher
        out.forward = effort(-lead_.y);  // meme entre deux prises, il finit de rattraper la vue
        // En haut ou en bas, le jeu n'avance plus : ne pas pousser dans le vide.
        if (any && std::abs(at.y - mark_) > 0.03) { mark_ = at.y; tried_ = 0; }
        if (going_) tried_ += dt; else tried_ = 0;
        if (tried_ > 700) out.forward = 0;
        break;
    case OFF:
        if (!any) enter(FREE, in.now);
        break;
    case OVER:
        out.over = true;
        out.toward = toward_;
        // Finir de monter et prendre pied, pas plus : la plateforme est peut-etre etroite.
        crossed_ += std::hypot(in.moved.x, in.moved.z);
        if (crossed_ > FOOTHOLD || in.now - since_ > 3500) enter(any ? OFF : FREE, in.now);
        break;
    case LEAVE:
        out.seat_key = held_ || !known;
        if (spent > 120) { if (!known) held_ = false; enter(FREE, in.now); }
        break;
    }
    return out;
}
