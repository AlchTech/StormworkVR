// Manettes Oculus Touch (Quest 2, 3, 3S) et mains nues, lues par OpenXR.
#pragma once
#include "core/hand.hpp"
#include <openxr/openxr.h>

namespace openxr_hands {
// Leve std::runtime_error si OpenXR refuse. hand_tracking : l'extension a ete activee.
void create(PFN_xrGetInstanceProcAddr get, XrInstance instance, XrSession session, bool hand_tracking);
void destroy();
// head : position de la tete, pour viser a main nue. in_menu change le sens des pincements.
hand::Pair read(XrSession session, XrSpace space, XrTime time, const cam::Mat4& head, bool in_menu, bool tracked_fingers);
void vibrate(XrSession session, int hand, float strength, float hertz, float lasts);
}
