// Mains du joueur, tenant une manette ou nues. Aucune dependance a OpenXR ni a Windows.
#pragma once
#include "core/camera_math.hpp"

namespace hand {
// Memes numeros que XR_EXT_hand_tracking (verifie dans headset/openxr_hands.cpp).
enum Joint {
    PALM, WRIST, THUMB_METACARPAL, THUMB_PROXIMAL, THUMB_DISTAL, THUMB_TIP,
    INDEX_METACARPAL, INDEX_PROXIMAL, INDEX_INTERMEDIATE, INDEX_DISTAL, INDEX_TIP,
    MIDDLE_METACARPAL, MIDDLE_PROXIMAL, MIDDLE_INTERMEDIATE, MIDDLE_DISTAL, MIDDLE_TIP,
    RING_METACARPAL, RING_PROXIMAL, RING_INTERMEDIATE, RING_DISTAL, RING_TIP,
    LITTLE_METACARPAL, LITTLE_PROXIMAL, LITTLE_INTERMEDIATE, LITTLE_DISTAL, LITTLE_TIP, JOINT_COUNT
};
inline cam::Vec3 position(const cam::Mat4& m) { return {m.at(0, 3), m.at(1, 3), m.at(2, 3)}; }
inline cam::Vec3 minus(cam::Vec3 a, cam::Vec3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }

struct Hand {
    bool visible = false;          // position connue
    bool guessed = false;          // perdue de vue, montree ou elle etait : voir LastSeen
    bool bare = false;             // main nue, sans manette
    cam::Mat4 grip, aim;           // main, et direction pointee (-z)
    bool has_joints = false;
    cam::Mat4 joints[JOINT_COUNT];  // -z vers le bout du doigt, y vers le dos de la main
    float trigger = 0, squeeze = 0, stick_x = 0, stick_y = 0;
    bool stick_click = false, low = false, high = false, menu = false;  // low = A/X, high = B/Y
    bool shown() const { return (visible || guessed) && has_joints; }
};
struct Pair {
    Hand hands[2];  // 0 gauche, 1 droite
    Hand& operator[](int i) { return hands[i]; }
    const Hand& operator[](int i) const { return hands[i]; }
};
}  // namespace hand
