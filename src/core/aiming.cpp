#include "core/aiming.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

namespace {
using cam::Vec3;
using hand::position;
constexpr int SAMPLES = 32;
constexpr double RUNNING = 4.5;  // m/s
constexpr double REACH = 8;  // metres ; au-dela, viser droit devant la main suffit
double wrap(double a) { return std::remainder(a, 6.283185307179586); }
Vec3 along(Vec3 from, Vec3 way, double d) { return {from.x + way.x * d, from.y + way.y * d, from.z + way.z * d}; }
double sample_distance(int i) { return 0.02 * std::pow(REACH / 0.02, double(i) / (SAMPLES - 1)); }  // de 2 cm a REACH
}  // namespace

void MouseAxis::observe(double angle) {
    seen_ = wrap(angle - last_);
    last_ = angle;
    if (++age_ < 4) return;  // la camera se met en place
    double best = 0;
    int found = -1;
    for (int lag = 0; lag < LAGS; ++lag) {
        Sums& s = sums_[lag];
        const double x = sent_[lag], y = seen_;
        for (double* v : {&s.moves, &s.n, &s.x, &s.y, &s.xx, &s.xy, &s.yy}) *v *= 0.99;
        if (std::abs(x) >= 2) s.moves += 1;
        s.n += 1; s.x += x; s.y += y; s.xx += x * x; s.xy += x * y; s.yy += y * y;
        // Variations autour de la moyenne : une rotation constante du bateau ne compte pas.
        const double vx = s.xx - s.x * s.x / s.n, vy = s.yy - s.y * s.y / s.n, both = s.xy - s.x * s.y / s.n;
        if (vx < 400 || s.moves < 4 || vy <= 0 || both <= 0) continue;  // pas encore de geste franc
        const double match = both * both / (vx * vy);
        if (match > best) { best = match; found = lag; }
    }
    if (found < 0 || best < 0.85) return;  // un saut de camera isole ne ressemble pas a nos commandes
    const Sums& s = sums_[found];
    const double measured = (s.xy - s.x * s.y / s.n) / (s.xx - s.x * s.x / s.n);
    if (measured < 2e-5 || measured > 0.03) return;
    lag_ = found;
    gain_ = measured;
    learned_ = true;
}

int MouseAxis::command(double error, double strength) {
    double pending = 0;  // deja envoye, pas encore visible
    for (int i = 0; i < lag_; ++i) pending += sent_[i] * gain_;
    const double left = error - pending;
    double want = std::abs(left) < 0.0015 ? 0 : left * strength / gain_ + rest_;
    want = (std::max)(-600.0, (std::min)(600.0, want));
    const int whole = int(std::lround(want));
    rest_ = want - whole;
    for (int i = LAGS - 1; i > 0; --i) sent_[i] = sent_[i - 1];
    sent_[0] = whole;
    return whole;
}

void MouseAxis::restart(double angle) {
    last_ = angle;
    rest_ = seen_ = 0;
    age_ = 0;
    for (double& v : sent_) v = 0;
    for (Sums& s : sums_) s = {};
}

std::vector<Vec3> Aiming::samples() const {
    std::vector<Vec3> points;
    if (!ray_known_) return points;
    for (int i = 0; i < SAMPLES; ++i) points.push_back(along(ray_from_, ray_way_, sample_distance(i)));
    return points;
}

void Aiming::measured(const std::vector<Vec3>& points, const std::vector<double>& clearance) {
    if (points.size() != size_t(SAMPLES) || clearance.size() != points.size()) return;
    double found = REACH;
    for (int i = 0; i < SAMPLES; ++i) {
        // Le point est passe derriere le decor de moins d'un pas : le rayon vient de le toucher.
        // Plus loin derriere, c'est un autre objet, plus proche de nous, qui le cache.
        const double here = sample_distance(i), before = i ? sample_distance(i - 1) : 0;
        // Au depart du rayon, la main est entree dans l'objet : elle le touche.
        if (clearance[i] > 0 || clearance[i] < -(i ? here - before + 0.1 : 0.5)) continue;
        const double open = i && clearance[i - 1] > 0 ? clearance[i - 1] : 0;
        found = before + (here - before) * (open > 0 ? open / (open - clearance[i]) : 0);
        break;
    }
    hit_ += (found - hit_) * (std::abs(found - hit_) > 0.5 ? 0.5 : 0.3);
}

void Aiming::stop() {
    anchored_ = ray_known_ = false;
    grasps_[0] = Grasp(true);
    grasps_[1] = Grasp(false);
    climb_.forget();
    stride_.stop();
    sent_[0] = sent_[1] = false;
}

std::string Aiming::describe() const {
    char line[400];
    std::snprintf(line, sizeof(line), "etat visee : souris %.5f / %.5f, retard %d / %d%s, ecart %.2f / %.2f deg, cap %.2f deg, decor %.2f m, yeux a la barre (%.2f %.2f %.2f), barre %.2f, cible (%.2f %.2f %.2f) depuis (%.2f %.2f %.2f)",
                  yaw_axis_.gain(), pitch_axis_.gain(), yaw_axis_.delay(), pitch_axis_.delay(), yaw_axis_.learned() ? "" : " (supposes)", error_yaw_ * 57.29578, error_pitch_ * 57.29578, anchor_ * 57.29578, hit_, eyes_at_helm_.x, eyes_at_helm_.y, eyes_at_helm_.z, helm_.angle(), told_target_.x, told_target_.y, told_target_.z, told_eyes_.x, told_eyes_.y, told_eyes_.z);
    return line;
}

// Yeux du personnage assis, dans le repere de sa barre ou de son manche (Part::eyes) : c'est ainsi qu'on sait quel poste il a pris.
constexpr double AT_HELM_WITHIN = 0.09, SEATED_WITHIN = 0.6, LEFT_HELM = 0.35;  // assis d'apres le jeu : seulement s'assurer que c'est bien a cette barre

void Aiming::steer(const Input& input, bool aimed, Output& result) {
    Helm::Input in;
    in.now = input.now;
    in.aimed = aimed;
    for (int i = 0; i < 2; ++i) {
        const Grasp::Wheel& wheel = grasps_[i].wheel();
        if (!wheel.on) continue;
        in.holding[i] = true;
        in.hand[i] = wheel.hand;
        in.sign = wheel.sign;
        wheel_ = wheel.id;
    }
    for (int i = 0; i < 2; ++i) if (grasps_[i].stick().on) in.holding[i] = true;  // un manche se prend comme une barre
    double nearest = 1e9;
    const parts::Visible* station = nullptr;
    for (const parts::Visible& v : input.around) if (v.part->kind >= parts::WHEEL) {
        if (v.id == wheel_) { in.full = v.part->full; in.most = v.part->most; }
        const Vec3 e = input.player_eyes;
        const Vec3 at{v.back.at(0, 0) * e.x + v.back.at(0, 1) * e.y + v.back.at(0, 2) * e.z + v.back.at(0, 3), v.back.at(1, 0) * e.x + v.back.at(1, 1) * e.y + v.back.at(1, 2) * e.z + v.back.at(1, 3),
                      v.back.at(2, 0) * e.x + v.back.at(2, 1) * e.y + v.back.at(2, 2) * e.z + v.back.at(2, 3)};
        const double off = cam::length(hand::minus(at, v.part->eyes));
        if (off > nearest) continue;
        nearest = off;
        station = &v;
        eyes_at_helm_ = at;
        // Dans les vagues, la mesure tremble : une fois assis, on ne l'est plus seulement s'il est parti, et pour de bon.
        if (off < (seated_ ? LEFT_HELM : input.posture == Posture::SEATED ? SEATED_WITHIN : AT_HELM_WITHIN)) { seated_ = true; seated_at_ = input.now; }
    }
    if (input.posture != Posture::UNKNOWN ? input.posture != Posture::SEATED : seated_ && input.now - seated_at_ > 400) seated_ = false;
    in.seated = seated_;
    told_ |= input.posture != Posture::UNKNOWN;
    in.unsure = told_ && input.posture == Posture::UNKNOWN;
    in.settled = !station || !station->part->roams || (sat_at_ && input.now - sat_at_ > 250);
    const Helm::Output helm = helm_.update(in);
    if (!in.seated) cockpit_ = false;
    else if (station) cockpit_ = station->part->kind == parts::STICK;
    result.cockpit = cockpit_;
    result.in_seat = in.seated || input.posture == Posture::SEATED;
    if (!helm_.taken()) sat_at_ = 0;
    else if (const bool sits = !sat_at_; sits || (returned_at_ && input.now - returned_at_ > 60)) {
        if (sits) sat_at_ = input.now;
        // On entre souvent dans un cockpit par le cote : une fois assis, regarder devant soi, dans l'axe du siege. De meme en fermant un menu :
        // la vue repartait du regard du personnage, de travers (partie du 30/12, en helicoptere).
        if (station) returned_at_ = 0;
        if (station && station->part->roams && anchored_) {
            const cam::Mat4& seat = station->place;
            result.anchor = anchor_ = wrap(anchor_ + std::atan2(seat.at(0, 2), -seat.at(2, 2)));
        }
    }
    result.at_helm = in.seated;
    result.steering = helm.held;
    result.seat_key |= helm.seat_key;
    if (helm_.angle() != 0) result.motions.push_back({wheel_, helm_.angle()});
    bool wheel = false;
    for (const Grasp& grasp : grasps_) wheel |= grasp.wheel().on;
    if (in.seated && (wheel || helm.steer != 0)) result.move_x = float(helm.steer);
    if (!in.seated) return;
    // Un manche donne deux axes ; le pouce de la main qui le tient donne les deux autres, et l'index sa gachette.
    const auto firm = [](float v) { return std::abs(v) > 0.20f ? v : 0.0f; };
    for (int i = 0; i < 2; ++i) if (const Grasp::Stick& stick = grasps_[i].stick(); stick.on) {
        const hand::Hand& hand = input.hands[i];
        result.flying = true;
        result.fire |= hand.trigger > 0.6f;
        if (stick.second) { result.pedals = float(stick.x); result.throttle = float(stick.y); continue; }
        result.move_x = float(stick.x);
        result.move_y = float(stick.y);
        if (firm(hand.stick_x) != 0) result.pedals = hand.stick_x;
        if (firm(hand.stick_y) != 0) result.throttle = hand.stick_y;
    }
    // Mains libres : le pouce droit donne les memes axes que s'il tenait le manche. A la barre ou au volant, de haut en bas seulement : de cote,
    // il tourne toujours la vue.
    if (const hand::Hand& right = input.hands[1]; !grasps_[1].stick().on) {
        if (cockpit_) {
            if (firm(right.stick_x) != 0) result.pedals = right.stick_x;
            if (firm(right.stick_y) != 0) result.throttle = right.stick_y;
        } else if (std::abs(right.stick_y) > 0.6f && std::abs(right.stick_y) > 1.5f * std::abs(right.stick_x)) result.throttle = right.stick_y;
    }
}

Aiming::Output Aiming::update(const Input& input, Log log) {
    Output result;
    const hand::Pair& state = input.hands;
    const cam::Mat4& head = input.head;
    const bool in_menu = input.in_menu;
    const auto now = input.now;
    const double dt = last_tick_ && now - last_tick_ < 100 ? double(now - last_tick_) / 1000 : 0.011;
    last_tick_ = now;
    const auto& left = state[0];
    const auto& right = state[1];
    result.move_x = left.stick_x;
    result.move_y = left.stick_y;
    for (int i = 0; i < 2; ++i) {
        const bool was_held = grasps_[i].held(), was_closed = grasps_[i].closed();
        static const std::vector<solid::Thing> nothing;
        grasps_[i].set_wheel(helm_.angle());
        grasps_[i].sit(sat_at_ && now - sat_at_ > 250);
        grasps_[i].ask(input.movable);
        grasps_[i].know(input.world, input.player_eyes, climb_.on_ladder(), input.posture == Posture::SWIMMING);
        grasps_[i].arm(input.armed[i]);
        const std::vector<solid::Thing>* things = input.things ? input.things : &nothing;
        // L'objet que tient l'autre main se prend aussi : il change alors de main.
        if (Grasp& other = grasps_[1 - i]; !was_held && other.bodily() && cam::length(hand::minus(hand::position(state[i].grip), hand::position(state[1 - i].grip))) < 0.8)
            if (solid::Thing thing = other.held_thing(state[1 - i].grip); thing.mesh) {
                thing.key = Grasp::PASSED;
                offered_[i] = *things;
                offered_[i].push_back(std::move(thing));
                things = &offered_[i];
            }
        grasps_[i].feel(state[i], *things, input.pushed[i]);
        grasps_[i].update(state[i], input.around, !in_menu && !input.racks[i], now, input.carrying[i], input.missed[i], &input.carried_at[i]);
        if (!was_held && grasps_[i].bodily() && grasps_[i].taken().key == Grasp::PASSED) {
            const int from = 1 - i;
            grasps_[from].let_go();
            result.passed = i;
            result.held[from] = result.loose[from] = result.bodily[from] = result.wrapped[from] = false;
        }
        result.pulse[i] = grasps_[i].pulse();
        result.took[i] = grasps_[i].took_item();
        result.closed[i] = grasps_[i].closed();
        result.loose[i] = grasps_[i].loose();
        result.bodily[i] = grasps_[i].bodily();
        result.taken[i] = grasps_[i].taken();
        result.held[i] = grasps_[i].held();
        result.part[i] = grasps_[i].part();
        result.wrapped[i] = grasps_[i].wrapped();
        if (result.wrapped[i]) { result.shown_grip[i] = grasps_[i].shown_grip(state[i].grip); result.bends[i] = grasps_[i].bends(); result.settle[i] = grasps_[i].settle(); if (result.loose[i]) result.in_hand[i] = grasps_[i].held_thing(state[i].grip); }
        result.hanging[i] = grasps_[i].hanging();
        result.turning_key[i] = grasps_[i].turning_key();
        result.place[i] = grasps_[i].near_switch();
        if (result.hanging[i]) result.pull[i] = grasps_[i].pull();
        result.touching[i] = grasps_[i].touching() && !grasps_[i].held();
        if (grasps_[i].motion().id) result.motions.push_back(grasps_[i].motion());
        if (!grasps_[i].acting()) sent_[i] = false;
        // La main qui saisit commande ; une main qui se ferme dans le vide ne derange pas l'autre.
        const Grasp& other = grasps_[1 - i];
        if ((grasps_[i].held() && !was_held) || (grasps_[i].acting() && !sent_[i]) || (grasps_[i].closed() && !was_closed && !other.held())) active_hand_ = i;
    }
    if (!grasps_[active_hand_].touching() && !grasps_[active_hand_].held() && grasps_[1 - active_hand_].touching()) active_hand_ = 1 - active_hand_;
    if (!state[active_hand_].visible && state[1 - active_hand_].visible) active_hand_ = 1 - active_hand_;
    if (!grasps_[active_hand_].guides()) for (int i = 0; i < 2; ++i) if (input.armed[i] && (state[i].trigger > 0.3f || !input.armed[active_hand_])) active_hand_ = i;
    result.hand = active_hand_;
    const auto& hand = state[active_hand_];

    const bool known = input.player != nullptr;
    const Vec3 forward = known ? input.player->forward() : Vec3{0, 0, 1};
    const double yaw = std::atan2(forward.x, forward.z), pitch = std::asin((std::max)(-1.0, (std::min)(1.0, forward.y)));

    // Le bateau ou le vehicule tourne : tourner la vue avec lui.
    if (known && anchored_) {
        if (input.jolted) yaw_axis_.restart(yaw), pitch_axis_.restart(pitch);
        else yaw_axis_.observe(yaw), pitch_axis_.observe(pitch);
        anchor_ = wrap(anchor_ + input.carried);
    }
    if (in_menu && input.hold_view && anchored_) {
        ray_known_ = false;
        result.anchored = true;
        result.anchor = anchor_;
        return result;
    }
    // Une main perdue de vue un instant ne doit pas faire sauter l'image ; sans main du tout, la souris reprend.
    if (hand.visible) hand_seen_ = now;
    const char* obstacle = in_menu ? "menu" : !known ? "camera du personnage inconnue" : input.steep ? "forte inclinaison" : now - hand_seen_ >= 3000 ? "aucune main" : nullptr;
    if (obstacle != obstacle_) {
        obstacle_ = obstacle;
        log((std::string("visee par la main : ") + (obstacle ? obstacle : "active")).c_str());
    }
    const bool usable = !obstacle;
    if (usable != anchored_) {
        anchored_ = usable;
        returned_at_ = usable ? now : 0;
        anchor_ = yaw;
        yaw_axis_.restart(yaw);
        pitch_axis_.restart(pitch);
    }
    ray_known_ = hand.visible && !in_menu;
    if (ray_known_) {
        ray_from_ = position(hand.aim);
        ray_way_ = {-hand.aim.at(0, 2), -hand.aim.at(1, 2), -hand.aim.at(2, 2)};
    }
    result.distance = hit_;
    result.anchored = anchored_;
    result.anchor = anchor_;
    if (!anchored_) {
        // Pas de visee a la main ici (forte inclinaison) : fermer la main actionne ce qui est au centre.
        for (int i = 0; i < 2; ++i) result.grab[i] = grasps_[i].closed() && !(seated_ && grasps_[i].part());
        steer(input, false, result);
        return result;
    }
    result.active = hand.visible && input.armed[active_hand_];

    // Stick droit : tourner la vue (le jeu ne le recoit plus). Sauf au manche, tenu ou non : c'est alors le palonnier.
    const float spin = grasps_[1].stick().on || cockpit_ ? 0 : right.stick_x;
    if (std::abs(spin) < 0.4f) snapped_ = false;
    if (input.snap > 0) {
        if (!snapped_ && std::abs(spin) > 0.7f) { snapped_ = true; result.anchor = anchor_ = wrap(anchor_ + (spin > 0 ? 1 : -1) * input.snap); }
    } else if (std::abs(spin) > 0.15f) {
        const double push = (std::abs(spin) - 0.15) / 0.85;
        result.anchor = anchor_ = wrap(anchor_ + (spin > 0 ? 1 : -1) * push * push * 2.6 * input.turn_speed * dt);
    }
    // Direction oeil -> point touche par le rayon de la main.
    // Au contact, c'est le point touche qui compte ; il ne bouge plus pendant que la poignee descend.
    const Grasp& grasp = grasps_[active_hand_];
    result.contact = (grasp.guides() && !grasp.bodily()) || input.store;
    const Vec3 ahead{-head.at(0, 2) * 5, -head.at(1, 2) * 5, -head.at(2, 2) * 5};
    // Pendant qu'on passe un bord, regarder devant : la prise est deja sous nous, puis derriere.
    const Vec3* over = climb_.going_over();
    told_target_ = input.store ? *input.store : grasp.target();
    told_eyes_ = input.player_eyes;
    // Une arme : l'arme bouche la mesure de distance. Reglee loin, la balle reste a moins de 3 cm de la ligne de mire, a toute portee.
    constexpr double ZEROED = 25;
    const Vec3 above{ahead.x, 1.6 * std::hypot(ahead.x, ahead.z) + 1, ahead.z};
    const Vec3 target = input.sky && !input.store ? above : over ? Vec3{over->x, -0.2 * std::hypot(over->x, over->z), over->z} : result.contact ? hand::minus(told_target_, input.player_eyes) : result.active ? hand::minus(along(ray_from_, ray_way_, input.shoots ? ZEROED : hit_), input.player_eyes) : ahead;
    const double size = (std::max)(1e-3, cam::length(target));
    double error_yaw = wrap(anchor_ + std::atan2(target.x, -target.z) - yaw), aim_pitch = std::asin(target.y / size);
    if (grasp.loose() && !grasp.bodily()) {
        // Le jeu tient l'objet dans l'axe du regard, a la distance de la prise. Viser le sol l'y enfoncerait, et la physique
        // l'expulserait ; tourner d'un coup le ferait lacher.
        if (!lifting_[active_hand_]) reach_ = size;
        else {
            // Un peu plus haut que la main : l'objet quitte son support, et on voit tout de suite que le jeu l'a pris.
            aim_pitch = (std::max)(aim_pitch + 0.10, -std::asin((std::min)(0.95, 0.95 / (std::max)(1.0, reach_))));
            const double most = 2.5 * dt;
            error_yaw = (std::max)(-most, (std::min)(most, error_yaw)) / 0.65;
            aim_pitch = pitch + (std::max)(-most, (std::min)(most, aim_pitch - pitch)) / 0.65;
        }
    }
    else if (grasp.placing()) {  // poser : baisser le regard sans secouer l'objet
        const double most = 4 * dt;
        error_yaw = (std::max)(-most, (std::min)(most, error_yaw)) / 0.65;
        aim_pitch = pitch + (std::max)(-most, (std::min)(most, aim_pitch - pitch)) / 0.65;
    }
    const double error_pitch = aim_pitch - pitch;
    error_yaw_ = error_yaw;
    error_pitch_ = error_pitch;
    const int dx = input.jolted ? 0 : yaw_axis_.command(error_yaw, 0.65), dy = input.jolted ? 0 : pitch_axis_.command(error_pitch, 0.65);
    result.look_x = dx;
    result.look_y = -dy;
    // Actionner quand la main a bouge, une fois la visee en place : au plus un quart de seconde plus tard.
    const bool aimed = std::abs(error_yaw) < 0.03 && std::abs(error_pitch) < 0.03;
    const bool settled = std::abs(error_yaw) < 0.012 && std::abs(error_pitch) < 0.012;
    for (int i = 0; i < 2; ++i) {
        const bool was_sent = sent_[i];
        if (grasps_[i].acting() && (grasps_[i].dropping() || (i == active_hand_ && ((grasps_[i].precise() ? settled : aimed) || now - grasps_[i].acted_at() > (grasps_[i].takes() ? 1500u : grasps_[i].brief() || grasps_[i].precise() ? 700u : 200u))))) sent_[i] = true;
        if (sent_[i] && !was_sent) sent_at_[i] = now;
        // Objet du decor : un appui bref le prend, un appui long le lancerait.
        if (grasps_[i].brief() && sent_[i] && now - sent_at_[i] > 130) { grasps_[i].tapped(); sent_[i] = false; }
        if (!grasps_[i].loose()) lifting_[i] = false;
        else if (sent_[i] && !lifting_[i] && now - sent_at_[i] > 110) { lifting_[i] = true; lifted_from_[i] = forward; grasps_[i].tapped(); sent_[i] = false; }
        if (lifting_[i]) result.should_move[i] = reach_ * cam::length(hand::minus(forward, lifted_from_[i]));
        result.grab[i] = sent_[i];
    }
    // Ranger un equipement sur son support : un appui bref, une fois bien vise ; un autre plus tard si le jeu n'a rien fait.
    if (!input.store) store_since_ = stored_at_ = 0;
    else {
        if (!store_since_) store_since_ = now;
        // Jamais avant que le regard y soit : en chemin, il passe sur les objets voisins et le jeu les prenait.
        if ((settled || (aimed && now - store_since_ > 400)) && (!stored_at_ || now - stored_at_ > 700)) stored_at_ = now;
        result.grab[input.storing] = stored_at_ && now - stored_at_ < 130;
    }
    // Marcher la ou l'on regarde, meme si le corps est tourne vers la main.
    const double look = anchor_ + std::atan2(-head.at(0, 2), head.at(2, 2)), turn = look - yaw;
    // Assis dans un vehicule, le stick pilote : toute sa course. Si le jeu ne le dit pas : le corps n'avance pas.
    const bool pushing = std::hypot(left.stick_x, left.stick_y) > 0.4, told = input.posture != Posture::UNKNOWN;
    stuck_ = !pushing ? 0 : std::hypot(input.moved.x, input.moved.z) < 0.15 * dt ? (std::min)(0.5, stuck_ + dt) : (std::max)(0.0, stuck_ - dt);
    if (left.stick_click && pushing) running_ = true;
    if (!pushing) running_ = false;  // un clic suffit pour courir, jusqu'au prochain arret
    const Stride::Step walk = stride_.update(left.stick_x, left.stick_y, running_ ? RUNNING : input.walk_speed, dt);
    const auto turned = [&](Stride::Step s) { return Stride::Step{s.x * std::cos(turn) + s.y * std::sin(turn), -s.x * std::sin(turn) + s.y * std::cos(turn)}; };
    if (told ? input.posture == Posture::SEATED : seated_ || stuck_ > 0.35) {
        const Stride::Step free = Stride::shape(left.stick_x, left.stick_y), raw = told ? free : turned(free);  // un siege n'a que faire du regard
        result.move_x = float(raw.x);
        result.move_y = float(raw.y);
        gait_.stop();
    } else {
        const Stride::Step wished = turned(walk);
        const Vec3& a = input.walk_ahead;
        const Stride::Step seen = stride_.shown();
        result.walking = walk.x != 0 || walk.y != 0 || seen.x != 0 || seen.y != 0;
        // A l'arret, aucune touche : BodyMoves ramene le corps sous la vue. Les deux a la fois le faisaient trembler sur place.
        if (told && !result.walking) gait_.stop();
        const Gait::Order step = told && !result.walking ? Gait::Order{} : gait_.push({a.x * std::cos(yaw) - a.z * std::sin(yaw), a.x * std::sin(yaw) + a.z * std::cos(yaw)}, wished, dt, input.can_walk);
        result.move_x = float(step.x);
        result.move_y = float(step.y);
        result.slow = step.slow;
        result.walk = {seen.y * std::sin(look) + seen.x * std::cos(look), 0, seen.y * std::cos(look) - seen.x * std::sin(look)};
    }
    // Accroche au decor : le corps va la ou le bras le tire.
    Climb::Input grip;
    grip.now = now;
    grip.aimed = aimed;
    grip.moved = input.moved;
    grip.posture = input.posture;
    grip.leave = std::hypot(left.stick_x, left.stick_y) > 0.5;
    grip.dropped = left.low;
    grip.unseen = (result.hanging[0] && !state[0].visible) || (result.hanging[1] && !state[1].visible);
    grip.rungs = grasps_[0].on_rungs() || grasps_[1].on_rungs();
    grip.sure = grasps_[0].surely() || grasps_[1].surely();
    for (int i = 0; i < 2; ++i) { grip.hanging[i] = result.hanging[i] && grasps_[i].settled() && state[i].visible; grip.pull[i] = hand::minus(result.pull[i], input.lead); grip.anchor[i] = along(grasps_[i].anchor(), input.lead, 1); grip.edge[i] = grasps_[i].on_edge(); grip.into[i] = grasps_[i].into(); }
    const Climb::Output climb = climb_.update(grip);
    result.seat_key = climb.seat_key;
    result.on_ladder = climb.ladder;
    result.climbing = climb.ladder || climb.over || climb.seat_key || (grip.rungs && grip.sure);
    result.lead = climb.lead;
    result.lead_steady = climb.steady;
    if (climb.hand >= 0) active_hand_ = climb.hand;  // viser la prise qui tire
    if (climb.moving || climb.over) result.walking = result.slow = false;
    if (climb.over) result.slow = input.can_walk;  // prendre pied au pas : la plateforme est peut-etre etroite
    if (climb.moving) { result.move_x = 0; result.move_y = float(climb.forward); }
    if (climb.over) {
        const double way = anchor_ + std::atan2(climb.toward.x, -climb.toward.z) - yaw;
        result.move_x = float(std::sin(way));
        result.move_y = float(std::cos(way));
    }
    steer(input, aimed, result);
    return result;
}
