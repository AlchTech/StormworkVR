#include "core/object_carrier.hpp"
#include "core/wrap.hpp"
#include <algorithm>
#include <cmath>

namespace {
// Le jeu recentre le monde par bonds de 1000 m.
double apart(const double* a, const float* world) {
    double sum = 0;
    for (int i = 0; i < 3; ++i) { const double d = std::remainder(a[i] - world[12 + i], 1000.0); sum += d * d; }
    return std::sqrt(sum);
}
cam::Vec3 place_of(const cam::Mat4& m) { return {m.at(0, 3), m.at(1, 3), m.at(2, 3)}; }
double away(cam::Vec3 a, cam::Vec3 b) { return cam::length({a.x - b.x, a.y - b.y, a.z - b.z}); }
}

void ObjectCarrier::hold(int index, const Hold& hold) {
    Hand& hand = hands_[index];
    if (hold.on && !hand.now.on) {
        hand = {};
        hand.stage = hold.physical ? CARRIED : TAKEN;
        hand.physical = hold.physical;
        hand.since = frame_;
        hand.seen = frame_;
        for (int i = 0; i < 3; ++i) hand.from[i] = hand.at[i] = hold.at[i];
    } else if (!hold.on && hand.stage == CARRIED) {
        // Le jeu tient l'objet deux metres devant : a l'ouverture de la main, l'y amener en douceur plutot que d'un bond.
        hand.stage = FALLING;
        hand.since = frame_;
        if (!hand.physical) hand.left = hand.now.grip * hand.now.settle * hand.offset;
    } else if (!hold.on && hand.stage == TAKEN) {
        hand.stage = WATCHED;
        hand.since = frame_;
    } else if (!hold.on && (hand.stage == WATCHED || hand.stage == STRAY)) {
        if (frame_ > hand.since + WATCH) hand = {};
    } else if (!hold.on && !(hand.stage == FALLING && frame_ <= hand.since + (hand.physical ? SETTLES : FALL))) hand = {};
    else if (hand.stage == TAKEN && hold.should_move < 0.15) hand.since = frame_;
    else if (hand.stage == TAKEN && frame_ > hand.since + PATIENCE) hand.stage = MISSED;
    hand.now = hold;
}

void ObjectCarrier::pass(int from, int to, const cam::Mat4& grip) {
    Hand& hand = hands_[to] = hands_[from];
    hands_[from] = {};
    hand.offset = cam::rigid_inverse(grip) * hand.drawn;
    hand.now.grip = grip;
    hand.now.settle = {};
    hand.shown = 0;
}
bool ObjectCarrier::places(int index, cam::Mat4& wanted, cam::Mat4& real) const {
    const Hand& hand = hands_[index];
    if (!hand.physical || hand.stage != CARRIED || !hand.placed || frame_ > hand.seen + 3) return false;
    wanted = hand.wanted;
    real = hand.pose;
    return true;
}

bool ObjectCarrier::draw(unsigned buffer, const float* world, const cam::Mat4& to_rest, float* out) {
    if (std::abs(cam::length({world[0], world[1], world[2]}) - 1) > 0.01) return false;
    for (Hand& hand : hands_) {
        if (hand.stage == FREE || hand.stage == MISSED) continue;
        const auto piece = std::find_if(hand.pieces.begin(), hand.pieces.end(), [&](const Hand::Piece& p) { return p.buffer == buffer; });
        const bool known = piece != hand.pieces.end();
        if (known ? apart(hand.at, world) > 1.0 : (hand.stage != TAKEN && hand.stage != WATCHED && !(hand.physical && hand.pieces.size() < 8)) || (apart(hand.from, world) > 0.01 && away(place_of(to_rest * cam::Mat4::from(world)), hand.now.origin) > 0.04)) continue;  // sur un bateau, il a avance avec nous
        const size_t which = size_t(piece - hand.pieces.begin());
        if (!known) { hand.pieces.push_back({}); hand.pieces.back().buffer = buffer; }
        if (which) {
            Hand::Piece& other = hand.pieces[which];
            other.place = to_rest * cam::Mat4::from(world);
            if (hand.physical) other.place.at(1, 3) = hand.now.grip.at(1, 3) + std::remainder(other.place.at(1, 3) - hand.now.grip.at(1, 3), 1000);
            other.at = frame_;
            if (!other.fixed && hand.seen == frame_) { other.fixed = true; other.on_main = cam::rigid_inverse(hand.pose) * other.place; }
            if (!other.fixed || hand.stage == WATCHED || hand.stage == STRAY) return false;
            (cam::rigid_inverse(to_rest) * hand.drawn * other.on_main).to(out);
            return true;
        }
        for (int i = 0; i < 3; ++i) hand.at[i] = world[12 + i];
        cam::Mat4 place = to_rest * cam::Mat4::from(world);
        if (hand.physical) place.at(1, 3) = hand.now.grip.at(1, 3) + std::remainder(place.at(1, 3) - hand.now.grip.at(1, 3), 1000);  // voir held_objects : il saute 1000 m plus haut un instant
        hand.seen = frame_;
        hand.real = place_of(place);
        hand.pose = hand.drawn = place;
        for (Hand::Piece& other : hand.pieces) if (!other.fixed && other.at == frame_) { other.fixed = true; other.on_main = cam::rigid_inverse(place) * other.place; }
        if (!hand.placed) {
            hand.placed = true;
            hand.first = place;
            hand.offset = cam::rigid_inverse(hand.now.grip) * place;
        }
        if (hand.stage == TAKEN || hand.stage == WATCHED) {
            // Bouger dans le monde et par rapport a nous : ni le bateau qui avance, ni nous qui marchons.
            const cam::Vec3 a = place_of(place), b = place_of(hand.first);
            if (apart(hand.from, world) > 0.04 && cam::length({a.x - b.x, a.y - b.y, a.z - b.z}) > 0.04) {
                if (hand.stage == WATCHED) hand.since = frame_;
                hand.stage = hand.stage == WATCHED ? STRAY : CARRIED;
            }
        }
        if (hand.stage == WATCHED || hand.stage == STRAY) return false;  // plus dans la main : la ou le jeu le montre
        if (hand.stage == FALLING) {
            const double t = (std::min)(1.0, double(frame_ - hand.since) / double(hand.physical ? SETTLES : FALL)), k = t * t * (3 - 2 * t);
            place = enfold::blend(hand.left, place, k);  // position et orientation : il ne pivote pas d'un coup
        } else {
            // Il vient dans la main en un dixieme de seconde, sans bond.
            const double t = (std::min)(1.0, double(++hand.shown) / double(COMES)), k = t * t * (3 - 2 * t);
            place = enfold::blend(hand.now.grip * hand.offset, hand.now.grip * hand.now.settle * hand.offset, k);
            hand.wanted = place;
            if (hand.physical) {  // un mur, une table l'arrete : le montrer la ou il est, pas a travers
                const double apart = (std::min)(1.0, (std::max)(0.0, (away(place_of(place), hand.real) - WITH) / (AWAY - WITH)));
                hand.left = place = enfold::blend(place, hand.pose, apart * apart * (3 - 2 * apart));
            }
        }
        hand.drawn = place;
        (cam::rigid_inverse(to_rest) * place).to(out);
        return true;
    }
    return false;
}
