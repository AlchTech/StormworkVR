#include "core/gestures.hpp"
#include <cmath>

using namespace hand;

namespace {
double apart(cam::Vec3 a, cam::Vec3 b) { return cam::length(minus(a, b)); }

// Repere dont -z suit la direction donnee.
cam::Mat4 looking(cam::Vec3 from, cam::Vec3 way) {
    const cam::Vec3 back = cam::scale(way, -1 / cam::length(way));
    cam::Vec3 right = cam::cross({0, 1, 0}, back);
    if (cam::length(right) < 1e-3) right = {1, 0, 0};
    right = cam::scale(right, 1 / cam::length(right));
    const cam::Vec3 up = cam::cross(back, right), axes[4] = {right, up, back, from};
    cam::Mat4 r;
    for (int c = 0; c < 4; ++c) { r.at(0, c) = axes[c].x; r.at(1, c) = axes[c].y; r.at(2, c) = axes[c].z; }
    return r;
}
}  // namespace

void gestures::BareHand::use(Hand& hand, bool left, const cam::Mat4& head, bool in_menu) {
    const bool was_fist = shape_.fist;
    shape_ = recognize(hand.joints, shape_);
    const Shape& g = shape_;
    const cam::Vec3 palm = position(hand.joints[PALM]);
    if (g.fist) {
        if (!was_fist) fist_start_ = palm;
        const cam::Vec3 moved = minus(palm, fist_start_);
        const double yaw = std::atan2(head.at(0, 2), head.at(2, 2)), reach = 0.10;  // 10 cm = a fond
        const auto limit = [](double v) { return float(v < -1 ? -1 : v > 1 ? 1 : v); };
        hand.stick_x = limit((moved.x * std::cos(yaw) - moved.z * std::sin(yaw)) / reach);
        hand.stick_y = left ? limit(-(moved.x * std::sin(yaw) + moved.z * std::cos(yaw)) / reach) : 0;
    }
    hand.trigger = (in_menu ? g.pinch[0] : g.pinch[1]) ? 1.0f : 0.0f;
    hand.squeeze = !in_menu && g.pinch[0] ? 1.0f : 0.0f;
    if (left) { hand.menu = g.pinch[3]; hand.low = g.pinch[2]; }
    else hand.high = g.pinch[2];
    // Viser comme dans le menu Meta : de l'epaule vers le point de pincement.
    const cam::Vec3 thumb = position(hand.joints[THUMB_TIP]), knuckle = position(hand.joints[INDEX_PROXIMAL]);
    const cam::Vec3 from = cam::scale({thumb.x + knuckle.x, thumb.y + knuckle.y, thumb.z + knuckle.z}, 0.5);
    const double yaw = std::atan2(head.at(0, 2), head.at(2, 2)), out = left ? -0.16 : 0.16;
    const cam::Vec3 shoulder{head.at(0, 3) + out * std::cos(yaw), head.at(1, 3) - 0.20, head.at(2, 3) - out * std::sin(yaw)};
    hand.aim = looking(from, minus(from, shoulder));
}

gestures::Shape gestures::recognize(const cam::Mat4* j, const Shape& previous) {
    Shape now;
    const cam::Vec3 wrist = position(j[WRIST]), thumb = position(j[THUMB_TIP]);
    const int tips[4] = {INDEX_TIP, MIDDLE_TIP, RING_TIP, LITTLE_TIP};
    // Ecarts rapportes a la taille de la main (poignet -> base du majeur, 9,5 cm en moyenne).
    const double unit = apart(wrist, position(j[MIDDLE_PROXIMAL])) / 0.095;
    // Poing : chaque bout de doigt est plus pres du poignet que l'articulation du milieu.
    int curled = 0;
    for (int tip : tips)
        if (apart(position(j[tip]), wrist) < apart(position(j[tip - 2]), wrist) * (previous.fist ? 1.06 : 0.97)) ++curled;  // seuils differents : pas de clignotement
    now.fist = curled == 4;
    if (now.fist) return now;
    // Un seul pincement a la fois : le doigt le plus proche du pouce.
    int best = -1;
    double nearest = 1;
    for (int f = 0; f < 4; ++f) {
        const double gap = apart(position(j[tips[f]]), thumb) / unit;
        if (gap < (previous.pinch[f] ? 0.035 : 0.020) && gap < nearest) { nearest = gap; best = f; }
    }
    if (best >= 0) now.pinch[best] = true;
    return now;
}

void gestures::imagine_joints(Hand& hand, bool left, const float* bends, const Curls* curls) {
    const float held[5] = {hand.squeeze, hand.trigger, hand.squeeze, hand.squeeze, hand.squeeze};
    const float* bend_of = bends ? bends : held;
    // Repli demande a une articulation d'un doigt.
    const auto at_joint = [&](int finger, int joint) { return double(curls ? curls->at[finger][joint] : bend_of[finger]); };
    // Repere de la main : doigts vers -z, dos vers y, pouce du cote -x (main droite).
    const double s = left ? -1 : 1;
    cam::Mat4 axes;
    for (int c = 0; c < 3; ++c) for (int l = 0; l < 3; ++l) axes.at(l, c) = 0;
    axes.at(2, 0) = axes.at(0, 1) = s;
    axes.at(1, 2) = 1;
    const cam::Mat4 wrist = hand.grip * axes * cam::pose(0, 0, 0, 1, {0, 0.022, 0.068});
    // Positions au repos, relevees sur le modele de main : decalage et inclinaison depuis le poignet.
    const auto move = [](double x, double y, double z) { return cam::pose(0, 0, 0, 1, {x, y, z}); };
    const auto bend = [](double a) { return cam::pose(-std::sin(a / 2), 0, 0, std::cos(a / 2), {}); };
    const auto side = [&](double a) { return cam::pose(0, std::sin(s * a / 2), 0, std::cos(a / 2), {}); };
    const auto roll = [&](double a) { return cam::pose(0, 0, std::sin(s * a / 2), std::cos(a / 2), {}); };
    hand.joints[WRIST] = wrist;
    hand.joints[PALM] = wrist * move(0, -0.004, -0.062);
    struct Finger { int first; double x, y, z, splay, palm, a, b, c, rest, more; } fingers[4] = {  // rest : repli au repos ; more : ce qu'ajoute un repli complet
        {INDEX_METACARPAL, -0.010, -0.0055, -0.036, 0.24, 0.0575, 0.042, 0.024, 0.0116, 0.05, bends || curls ? 0.90 : 0.75},
        {MIDDLE_METACARPAL, -0.003, -0.0057, -0.029, 0.04, 0.0627, 0.0468, 0.0276, 0.0122, 0.12, 0.80},
        {RING_METACARPAL, 0.008, -0.0057, -0.027, -0.16, 0.0584, 0.0428, 0.0265, 0.0119, 0.16, 0.80},
        {LITTLE_METACARPAL, 0.023, -0.0094, -0.034, -0.30, 0.0418, 0.0345, 0.0202, 0.0119, 0.20, 0.78}};
    for (int i = 0; i < 4; ++i) {
        const Finger& f = fingers[i];
        const auto curl = [&](int joint) { return f.rest + f.more * at_joint(i + 1, joint); };
        cam::Mat4 at = wrist * move(s * f.x, f.y, f.z) * side(f.splay);
        hand.joints[f.first] = at;
        at = at * move(0, 0, -f.palm) * side(-f.splay * 0.7) * bend(curl(0) * 1.3);
        hand.joints[f.first + 1] = at;
        at = at * move(0, 0, -f.a) * bend(curl(1) * 1.6);
        hand.joints[f.first + 2] = at;
        at = at * move(0, 0, -f.b) * bend(curl(2) * 1.0);
        hand.joints[f.first + 3] = at;
        hand.joints[f.first + 4] = at * move(0, 0, -f.c);
    }
    cam::Mat4 at = wrist * move(s * -0.028, -0.019, -0.036) * side(0.55) * bend(0.35 + (curls ? 0.30 * curls->at[0][0] : 0)) * roll(1.0);
    hand.joints[THUMB_METACARPAL] = at;
    at = at * move(0, 0, -0.0325) * bend(0.10 + 0.25 * at_joint(0, 1));
    hand.joints[THUMB_PROXIMAL] = at;
    at = at * move(0, 0, -0.0338) * bend(0.10 + 0.45 * at_joint(0, 2));
    hand.joints[THUMB_DISTAL] = at;
    hand.joints[THUMB_TIP] = at * move(0, 0, -0.0149);
    hand.has_joints = true;
}

void gestures::resize(Hand& hand, double size) {
    if (!hand.has_joints || size == 1) return;
    const cam::Vec3 center = position(hand.grip);
    for (cam::Mat4& joint : hand.joints)
        for (int l = 0; l < 3; ++l) {
            const double c = l == 0 ? center.x : l == 1 ? center.y : center.z;
            for (int k = 0; k < 3; ++k) joint.at(l, k) *= size;
            joint.at(l, 3) = c + (joint.at(l, 3) - c) * size;
        }
}
