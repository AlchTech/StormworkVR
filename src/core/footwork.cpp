#include "core/footwork.hpp"
#include "core/limb.hpp"
#include <algorithm>
#include <cmath>

using cam::Vec3;
using namespace limb;
using avatar::Foot;
namespace {
constexpr double PI = 3.14159265358979;
constexpr double APART = 0.095, SPREAD = 0.05, HEELS = 0.05;  // demi-ecart des chevilles debout ; en plus, accroupi ; derriere l'aplomb du cou : le milieu du pied est dessous
constexpr double STARTS = 0.35, STOPS = 0.18;             // metres par seconde
constexpr double LEAN = 0.35;                             // le plus qu'on se penche sans bouger les pieds
constexpr double STRIDES = 0.13, PIVOTS = 0.55;           // sur place : metres, radians dont un pied peut etre en retard
double smooth(double t) { t = (std::max)(0.0, (std::min)(1.0, t)); return t * t * (3 - 2 * t); }
double held(double v, double lo, double hi) { return (std::max)(lo, (std::min)(hi, v)); }
double angle(double a) { return std::remainder(a, 2 * PI); }
double follow(double dt, double tau) { return 1 - std::exp(-dt / tau); }
Vec3 flat(Vec3 v) { return {v.x, 0, v.z}; }
Vec3 mix(Vec3 a, Vec3 b, double k) { return add(cam::scale(a, 1 - k), cam::scale(b, k)); }
Foot planted(Vec3 under, double hips, double down, double size, int i) {
    const double side = i ? 1 : -1, low = smooth(down / 0.4);
    return {add(flat(under), turn(heading(hips), {side * (APART + SPREAD * low) * size, 0, (HEELS + side * 0.05 * low) * size})), hips - side * 0.12};
}
}  // namespace

avatar::Stand Footwork::settled(Vec3 neck, double turned, double down, double size) {
    avatar::Stand out;
    out.known = true;
    out.under = flat(neck);
    out.hips = turned;
    for (int i = 0; i < 2; ++i) out.foot[i] = planted(neck, turned, down, size, i);
    return out;
}

avatar::Stand Footwork::update(const Input& in) {
    const double dt = in.now - last_, down = avatar::lowered(in.neck.y, in.ground, in.size);
    if (last_ >= 0 && dt <= 0) return stand_;
    const bool fresh = last_ < 0 || dt > 0.3 || cam::length(in.moved) > 0.5 || cam::length(flat(sub(in.neck, neck_))) > 0.5;
    last_ = in.now;
    neck_ = in.neck;
    if (fresh) {
        stand_ = settled(in.neck, in.turned, down, in.size);
        speed_ = {};
        walks_ = false;
        aside_ = 0, off_since_ = in.now;
        for (Swing& s : swing_) s = {};
        return stand_;
    }
    // Ce qui touche le pont part avec lui.
    const auto passes = [&](Vec3 p) { return flat(sub(turn(heading(in.spun), p), in.moved)); };
    for (int i = 0; i < 2; ++i) if (!swing_[i].on) stand_.foot[i].at = passes(stand_.foot[i].at), stand_.foot[i].turned += in.spun;
    if (!walks_) stand_.under = passes(stand_.under);
    speed_ = mix(speed_, flat(cam::scale(in.moved, 1 / dt)), follow(dt, 0.12));
    const double pace = cam::length(speed_);
    const bool walked = walks_;
    walks_ = pace > (walks_ ? STOPS : STARTS);

    // De cote, les hanches se tournent vers ou l'on va, le buste non ; a reculons, elles restent devant.
    double aside = 0;
    if (walks_) {
        const Vec3 way = turn(heading(-in.turned), speed_);
        double a = std::atan2(way.x, -way.z);  // positif vers la droite
        backwards_ = std::abs(a) > (backwards_ ? 1.35 : 1.85);
        if (backwards_) a = angle(a - PI);
        aside = -held(0.75 * a, -0.70, 0.70) * smooth(pace / 0.8);
    } else backwards_ = false;
    aside_ += (aside - aside_) * follow(dt, 0.18);
    stand_.hips = in.turned + aside_;
    stand_.sinks += (0.036 * in.size * smooth(pace / 1.9) * walks_ - stand_.sinks) * follow(dt, 0.15);

    if (walks_) {
        stand_.under = mix(stand_.under, flat(in.neck), follow(dt, 0.10));
        if (!walked) {
            const Vec3 way = unit(speed_);
            const bool right = swing_[1].on || (!swing_[0].on && cam::dot(way, sub(stand_.foot[1].at, stand_.foot[0].at)) < -0.03);  // celui qui est deja en l'air, sinon celui de derriere
            phase_ = right ? 0.499 : 0.999, first_ = 0.5;
            for (Swing& s : swing_) s.on = false;
        }
        step(dt, in, down);
    } else {
        if (walked) stopped_at_ = in.now;
        // La tete s'ecarte des pieds : se pencher la fait aussi descendre. Plus loin que cela, ou plus longtemps, il a fait un pas.
        const Vec3 off = flat(sub(in.neck, stand_.under));
        const double away = cam::length(off), leans = (std::min)(LEAN, 0.08 + std::sqrt(1.3 * (std::max)(0.0, down - 0.02)));
        if (away < 0.05) off_since_ = in.now;
        if (away > leans) stand_.under = add(stand_.under, cam::scale(off, 1 - leans / away));
        if (in.now - off_since_ > 1.5) stand_.under = mix(stand_.under, flat(in.neck), follow(dt, 0.25));
        shuffle(dt, in, down);
    }
    return stand_;
}

// La marche : phase_ compte les foulees du pied gauche ; le droit est a l'oppose. Un pied est pose pendant « duty » de la foulee.
void Footwork::step(double dt, const Input& in, double down) {
    const double pace = cam::length(speed_);
    const Vec3 way = unit(speed_);
    const double along = std::abs(cam::dot(way, turn(heading(stand_.hips), {0, 0, -1})));
    const double reach = (std::min)(0.74, 0.42 + 0.22 * pace) * (0.55 + 0.45 * along) * (1 - 0.35 * smooth(down / 0.4)) * (backwards_ ? 0.94 : 1) * in.size;
    const double duty = pace < 1.8 ? held(0.60 - 0.133 * (pace - 1.2), 0.52, 0.60) : pace < 2.5 ? 0.52 - 0.143 * (pace - 1.8) : (std::max)(0.28, 0.42 - 0.056 * (pace - 2.5));
    const double stride = reach / duty, ahead = backwards_ ? 0.58 : 0.41;
    const double on = pace * dt / stride * (first_ > 0 ? 1.6 : 1);  // le premier pas part de pieds joints : plus court
    phase_ = std::fmod(phase_ + on, 1.0);
    first_ -= on;
    const double heels = backwards_ ? 0.45 : 0.80 * smooth((pace + 0.4) / 1.8) + 0.15 * smooth(pace - 1.2), toes = backwards_ ? 0 : 0.30 * smooth(pace / 1.2) * along, high = (std::min)(0.20, 0.030 + 0.030 * pace);
    for (int i = 0; i < 2; ++i) {
        // Il se pose au debut de sa foulee, donc le pied qui part en premier commence a la fin de la precedente.
        const double at = std::fmod(phase_ + (i ? 0.5 : 0) + duty, 1.0);
        Foot& foot = stand_.foot[i];
        Swing& swing = swing_[i];
        const Foot home = planted(stand_.under, stand_.hips, down, in.size, i);
        if (at >= duty) {
            if (!swing.on) swing.on = true, swing.from = foot;
            const double u = (at - duty) / (1 - duty), trails = 0.4 * (1 - duty) * stride, u2 = u * u, u3 = u2 * u;
            const Vec3 land = add(home.at, cam::scale(way, ahead * reach));
            foot.at = add(add(cam::scale(swing.from.at, 2 * u3 - 3 * u2 + 1), cam::scale(land, 3 * u2 - 2 * u3)), cam::scale(way, -trails * (u3 - 2 * u2 + u + u3 - u2)));
            foot.turned = swing.from.turned + angle(home.turned - swing.from.turned) * smooth(u);
            foot.heel = swing.from.heel * (1 - smooth(u / 0.60));
            foot.toes = toes * smooth((u - 0.45) / 0.50);
            foot.lift = swing.from.lift * (1 - smooth(u)) + high * in.size * std::sin(PI * u);
            foot.down = false;
        } else {
            swing.on = false;
            const double s = at / duty;
            foot.heel = heels * smooth((s - 0.42) / 0.58);
            foot.toes = toes * (1 - smooth(s / 0.20));
            foot.lift = 0;
            foot.down = true;
        }
    }
}

// Sur place : un pied a la fois, celui qui est le plus loin de l'endroit ou il devrait etre.
void Footwork::shuffle(double dt, const Input& in, double down) {
    const bool settling = in.now - stopped_at_ < 1.0;
    double late[2];
    for (int i = 0; i < 2; ++i) {
        Foot& foot = stand_.foot[i];
        Swing& swing = swing_[i];
        const Foot home = planted(stand_.under, stand_.hips, down, in.size, i);
        if (!foot.down && !swing.on) swing.on = true;
        if (swing.on && swing.part <= 0) swing = {true, foot, 0, 0.26};
        if (swing.on) {
            swing.part = (std::min)(1.0, swing.part + dt / swing.lasts);
            const double u = swing.part, k = smooth(u), goes = cam::length(sub(home.at, swing.from.at));
            foot.at = mix(swing.from.at, home.at, k);
            foot.turned = swing.from.turned + angle(home.turned - swing.from.turned) * k;
            foot.heel = swing.from.heel * (1 - k) + 0.22 * std::sin(PI * u) * (1 - u);
            foot.toes = swing.from.toes * (1 - k);
            foot.lift = swing.from.lift * (1 - k) + (0.025 + 0.10 * (std::min)(0.25, goes)) * in.size * std::sin(PI * u);
            foot.down = u >= 1;
            if (foot.down) swing = {};
        } else foot.heel *= std::exp(-dt / 0.06), foot.toes *= std::exp(-dt / 0.06), foot.lift = 0;
        late[i] = swing.on ? 0 : cam::length(sub(home.at, foot.at)) / STRIDES + std::abs(angle(home.turned - foot.turned)) / PIVOTS;
    }
    const int worst = late[1] > late[0];
    const double most = settling || stand_.foot[worst].heel > 0.02 ? 0.35 : 1;
    if (!swing_[0].on && !swing_[1].on && late[worst] > most) swing_[worst] = {true, stand_.foot[worst], 1e-6, 0.30}, stand_.foot[worst].down = false;
}
