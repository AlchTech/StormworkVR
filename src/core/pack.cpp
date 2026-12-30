#include "core/pack.hpp"
#include <algorithm>
#include <cmath>

using cam::Mat4;
using cam::Vec3;

namespace {
constexpr double NECK = 0.06, NAPE = 0.105, FREE = 1.2;       // des yeux au cou, a la nuque ; radians dont la tete tourne sans le corps
constexpr double HANDLE = 0.040, TIPS = 0.50;                 // la poignee au-dessus du sac ; radians dont il s'incline vers les yeux
constexpr double PITCH_X = 0.116, PITCH_Y = 0.138;            // entre deux compartiments
constexpr double POKES = 0.045, HOLSTER_BOTTOM = -0.112;      // un objet depasse au moins d'autant de son etui ; le fond de l'etui
Vec3 minus(Vec3 a, Vec3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
Vec3 at(const Mat4& m) { return {m.at(0, 3), m.at(1, 3), m.at(2, 3)}; }
Mat4 moved(Vec3 by) { return cam::pose(0, 0, 0, 1, by); }
Vec3 into(const Mat4& frame, Vec3 p) { return at(cam::rigid_inverse(frame) * moved(p)); }
// Un modele dans un repere : quel axe du modele va sur x, y, z, a quelle echelle, son milieu en middle. Le monde du jeu est en miroir : l'image l'est aussi.
Mat4 laid(const Mat4& seat, const int (&axis)[3], double scale, Vec3 middle, Vec3 lo, Vec3 hi) {
    const double mid[3] = {(lo.x + hi.x) / 2, (lo.y + hi.y) / 2, (lo.z + hi.z) / 2};
    Mat4 turn;
    for (double& v : turn.m) v = 0;
    turn.at(3, 3) = 1;
    for (int k = 0; k < 3; ++k) turn.at(k, axis[k]) = scale;
    const bool even = (axis[0] + 1) % 3 == axis[1];           // une permutation impaire retourne deja le modele
    if (even) turn.at(0, axis[0]) = -scale;
    for (int l = 0; l < 3; ++l) turn.at(l, 3) = (l == 0 ? middle.x : l == 1 ? middle.y : middle.z) - (turn.at(l, 0) * mid[0] + turn.at(l, 1) * mid[1] + turn.at(l, 2) * mid[2]);
    return seat * turn;
}
void by_size(Vec3 lo, Vec3 hi, int (&order)[3], double (&size)[3]) {  // axes, du plus long au plus court
    const double all[3] = {hi.x - lo.x, hi.y - lo.y, hi.z - lo.z};
    int k[3] = {0, 1, 2};
    std::sort(k, k + 3, [&](int a, int b) { return all[a] > all[b]; });
    for (int i = 0; i < 3; ++i) order[i] = k[i], size[i] = (std::max)(1e-4, all[k[i]]);
}
}

// Tourner la tete ne tourne pas le corps : il faut que les mains y soient allees aussi. D'elles, on sait de quel cote est la ligne qui les joint,
// et ou est leur milieu ; un seul des deux se trompe quand un bras se tend. Le buste suit la tete et les mains, du moins loin des deux.
void Pack::follow(const Mat4& head, const Vec3* left, const Vec3* right, double now) {
    const double level = std::hypot(head.at(0, 2), head.at(2, 2)), looks = level > 0.35 ? std::atan2(head.at(0, 2), head.at(2, 2)) : turned_;  // tete baissee : direction incertaine
    const double dt = now - last_, k = last_ > 0 && dt < 0.2 ? 1 - std::exp(-(std::max)(0.0, dt) / 0.25) : 1;
    last_ = now;
    const auto from_here = [&](double a) { return std::remainder(a - turned_, 6.283185307179586); };
    const auto least = [](double a, double b) { return a * b <= 0 ? 0.0 : std::abs(a) < std::abs(b) ? a : b; };
    const double off = from_here(looks);
    double hands = 0;
    if (left && right) {
        const Vec3 line{right->x - left->x, 0, right->z - left->z}, mid{(right->x + left->x) / 2 - head.at(0, 3) - NAPE * std::sin(turned_), 0, (right->z + left->z) / 2 - head.at(2, 3) - NAPE * std::cos(turned_)};
        const double wide = cam::length(line), out = cam::length(mid), by_line = from_here(std::atan2(-line.z, line.x)), by_mid = from_here(std::atan2(-mid.x, -mid.z));
        hands = out < 0.16 ? (wide > 0.25 ? by_line : 0) : wide < 0.15 ? by_mid : least(by_line, by_mid);
    }
    const double both = least(off, hands);
    turns_ = std::abs(both) > (turns_ ? 0.015 : 0.20);
    if (turns_) turned_ += both * (last_ > 0 && dt < 0.2 ? 1 - std::exp(-(std::max)(0.0, dt) / 0.22) : 1);
    if (const double left_over = from_here(looks); std::abs(left_over) > FREE) turned_ += (left_over - std::copysign(FREE, left_over)) * k;  // plus loin que ne va un cou
    turned_ = std::remainder(turned_, 6.283185307179586);
    const Vec3 neck{head.at(0, 3) + NECK * std::sin(turned_), head.at(1, 3), head.at(2, 3) + NECK * std::cos(turned_)};
    neck_ = {neck_.x + (neck.x - neck_.x) * k, neck_.y + (neck.y - neck_.y) * k, neck_.z + (neck.z - neck_.z) * k};
}

Vec3 Pack::out(Vec3 p) const {
    const double s = std::sin(turned_), c = std::cos(turned_);
    return {neck_.x + c * p.x + s * p.z, neck_.y + p.y, neck_.z - s * p.x + c * p.z};
}
Mat4 Pack::body() const { return cam::pose(0, std::sin(turned_ / 2), 0, std::cos(turned_ / 2), neck_); }
Vec3 Pack::shoulder(int side) const { return out({side ? -0.20 : 0.20, -0.10, 0.10}); }
Mat4 Pack::back_seat() const { return body() * moved({0.10, -0.26, 0.20}); }

void Pack::gird(const Mat4* right, const Mat4* left) {
    for (int side = 0; side < 2; ++side) {
        const double a = side ? -1.12 : 1.12;
        // Sans corps visible : aux memes endroits, sous le cou. z vers l'exterieur : devant (-z), tourne vers le cote.
        holster_[side] = right && left ? (side ? *left : *right) : body() * moved({0.20 * std::sin(a), -0.55, -0.05 - 0.26 * std::cos(a)}) * cam::pose(0, std::sin((3.14159265 - a) / 2), 0, std::cos((3.14159265 - a) / 2), {});
    }
}

Vec3 Pack::space_place(int index) {  // trois, trois, puis deux plus larges
    if (index >= 6) return {(index - 6.5) * PITCH_X * 1.5, -PITCH_Y, 0};
    return {(index % 3 - 1) * PITCH_X, (index < 3 ? 1 : 0) * PITCH_Y, 0};
}
Vec3 Pack::space_half(int index) { return {(index >= 6 ? 1.5 : 1.0) * PITCH_X / 2 - 0.003, PITCH_Y / 2 - 0.003, 0}; }
Mat4 Pack::space_seat(int index) const { return bag_ * moved(space_place(index)); }

int Pack::free_space() const { for (int i = 0; i < SPACES; ++i) if (space_[i] < 0) return i; return 0; }

void Pack::sort(const Inventory& bag, const int (&held)[2]) {
    if (!bag.known) return;
    const auto free_hip = [&] { return hip_[0] < 0 ? 0 : hip_[1] < 0 ? 1 : -1; };
    for (int& h : hip_) if (h >= 0 && !bag.id[h]) h = -1;     // pose, use
    if (!sorted_) {                                           // au chargement : les objets preferes, puis les premiers venus
        for (int side = 0; side < 2; ++side) for (int s = 1; s < Inventory::OUTFIT && wish_[side] && hip_[side] < 0; ++s) if (bag.id[s] == wish_[side] && hip_[1 - side] != s) hip_[side] = s;
        for (int s = 1; s < Inventory::OUTFIT; ++s) if (const int side = free_hip(); bag.id[s] && side >= 0 && hip_[0] != s && hip_[1] != s) hip_[side] = s;
    } else for (int s = 1; s < Inventory::OUTFIT; ++s) if (bag.id[s] && !before_[s] && hip_[0] != s && hip_[1] != s) {
        // Un nouvel objet prend une hanche libre, du cote de la main qui le tient si possible.
        const int near = held[0] == s ? 1 : 0, side = hip_[near] < 0 ? near : free_hip();
        if (side >= 0) hip_[side] = s;
    }
    // Chaque objet garde son compartiment ; un nouveau prend le premier vide.
    for (int& s : space_) if (s >= 0 && (!bag.id[s] || s == hip_[0] || s == hip_[1])) s = -1;
    for (int s = 1; s < Inventory::OUTFIT; ++s) if (bag.id[s] && s != hip_[0] && s != hip_[1] && std::find(std::begin(space_), std::end(space_), s) == std::end(space_)) space_[free_space()] = s;
    sorted_ = true;
    std::copy(std::begin(bag.id), std::end(bag.id), before_);
    for (int side = 0; side < 2; ++side) if (hip_[side] >= 0) wish_[side] = bag.id[hip_[side]];
}

void Pack::stow(int slot, Where where, int space) {
    if (slot <= LARGE || slot >= Inventory::OUTFIT) return;
    int* const inside = std::find(std::begin(space_), std::end(space_), slot);
    if (where == RIGHT_HIP || where == LEFT_HIP) {
        const int side = where == LEFT_HIP, other = hip_[side];
        if (other == slot) return;
        if (hip_[1 - side] == slot) hip_[1 - side] = other;   // echange ; sinon l'ancien va dans le sac, a sa place
        else if (inside != std::end(space_)) *inside = other;
        else if (other >= 0) space_[free_space()] = other;
        hip_[side] = slot;
    } else if (where == BAG) {
        for (int side = 0; side < 2; ++side) if (hip_[side] == slot) hip_[side] = -1, wish_[side] = 0;
        if (space < 0) space = inside != std::end(space_) ? int(inside - space_) : free_space();
        const int other = space_[space];
        if (other == slot) return;
        if (inside != std::end(space_)) *inside = other;      // deja occupe : echange
        else if (other >= 0) { space_[space] = -1; const int elsewhere = [&] { for (int i = 0; i < SPACES; ++i) if (space_[i] < 0 && i != space) return i; return space; }(); space_[elsewhere] = other; }
        space_[space] = slot;
    }
}

int Pack::space_at(Vec3 hand) const {
    if (bearer_ < 0) return -1;
    for (const Mat4& hip : holster_) if (cam::length(minus(hand, at(hip))) < 0.08) return -1;  // le bas du sac frole la hanche : la main dans l'etui l'emporte
    const Vec3 p = into(bag_, hand);
    int best = -1;
    double least = SPACE_REACH;
    for (int i = 0; i < SPACES; ++i) {
        const Vec3 c = space_place(i), half = space_half(i);  // du bord du compartiment ; au-dessus, on est encore loin de l'objet
        const double d = std::hypot((std::max)(0.0, std::abs(p.x - c.x) - half.x) + 0.3 * std::abs(p.x - c.x), (std::max)(0.0, std::abs(p.y - c.y) - half.y) + 0.3 * std::abs(p.y - c.y), 0.6 * (p.z - 0.04));
        if (d < least) { least = d; best = i; }
    }
    return best;
}

int Pack::under(Vec3 hand, const Inventory& bag) const {
    if (const int space = space_at(hand); space >= 0 && space_[space] >= 0 && bag.id[space_[space]]) return space_[space];
    int best = -1;
    double least = REACH;
    for (int side = 0; side < 2; ++side) if (hip_[side] >= 0 && bag.id[hip_[side]]) if (const double d = cam::length(minus(hand, at(holster_[side]))); d < least) { least = d; best = hip_[side]; }
    if (best < 0 && bag.id[LARGE] && cam::length(minus(hand, shoulder(0))) < SHOULDER) best = LARGE;
    return best;
}

Pack::Where Pack::over(Vec3 hand, int slot) const {
    const bool behind = cam::length(minus(hand, shoulder(0))) < SHOULDER || cam::length(minus(hand, shoulder(1))) < SHOULDER;
    if (slot == LARGE) return behind ? BACK : NOWHERE;
    if (space_at(hand) >= 0) return BAG;
    if (behind && bearer_ < 0) return BAG;
    Where best = NOWHERE;
    double least = STOW;
    for (int side = 0; side < 2; ++side) if (const double d = cam::length(minus(hand, at(holster_[side]))); d < least) { least = d; best = side ? LEFT_HIP : RIGHT_HIP; }
    return best;
}

bool Pack::calls_bag(Vec3 hand, const Inventory& bag) const {
    return bearer_ < 0 && (cam::length(minus(hand, shoulder(1))) < SHOULDER || (!bag.id[LARGE] && cam::length(minus(hand, shoulder(0))) < SHOULDER));
}

void Pack::carry(const Mat4& grip, const Vec3& eyes, double now) {
    if (bearer_ < 0) return;
    const Vec3 hand = at(grip);
    const double dt = now - carried_at_, dx = eyes.x - hand.x, dz = eyes.z - hand.z, flat = std::hypot(dx, dz);
    // Il pend de sa poignee, l'ouverture vers les yeux ; juste sous eux, il garde le sens qu'il avait.
    const double wanted = flat > 0.08 ? std::atan2(dx, dz) : faces_;
    const bool fresh = carried_at_ < taken_at_ || dt > 0.3;
    faces_ = fresh ? wanted : faces_ + std::remainder(wanted - faces_, 6.283185307179586) * (1 - std::exp(-(std::max)(0.0, dt) / 0.12));
    carried_at_ = now;
    bag_ = cam::pose(0, std::sin(faces_ / 2), 0, std::cos(faces_ / 2), hand) * cam::pose(std::sin(-TIPS / 2), 0, 0, std::cos(TIPS / 2), {}) * moved({0, -TALL - HANDLE, -DEEP / 2});
}

double Pack::unfolded(double now) const { const double t = (std::max)(0.0, (std::min)(1.0, (now - taken_at_) / 0.18)); return bearer_ >= 0 ? t * t * (3 - 2 * t) : 0; }

Mat4 Pack::lay_in_holster(const Mat4& seat, Vec3 lo, Vec3 hi) {
    int k[3];
    double size[3];
    by_size(lo, hi, k, size);
    const double scale = (std::min)({1.0, 0.165 / size[0], 0.084 / size[1], 0.046 / size[2]}), tall = scale * size[0];
    const int axis[3] = {k[1], k[0], k[2]};
    return laid(seat, axis, scale, {0, (std::max)(HOLSTER_BOTTOM + tall / 2, POKES - tall / 2), 0}, lo, hi);
}

Mat4 Pack::lay_in_space(const Mat4& seat, int index, Vec3 lo, Vec3 hi) {
    int k[3];
    double size[3];
    by_size(lo, hi, k, size);
    const Vec3 half = space_half(index);
    const bool lying = half.x > half.y;                       // les deux du bas sont plus larges que hauts
    const double scale = (std::min)({1.0, 1.75 * (lying ? half.x : half.y) / size[0], 1.75 * (lying ? half.y : half.x) / size[1], 0.080 / size[2]});
    const int axis[3] = {lying ? k[0] : k[1], lying ? k[1] : k[0], k[2]};
    return laid(seat, axis, scale, {0, 0, 0.010 + scale * size[2] / 2}, lo, hi);
}

Mat4 Pack::lay_on_back(const Mat4& seat, Vec3 lo, Vec3 hi) { return laid(seat, {0, 1, 2}, 1, {}, lo, hi); }
