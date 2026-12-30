#define XR_NO_PROTOTYPES
#include "openxr_hands.hpp"
#include "core/gestures.hpp"
#include <cmath>
#include <cstring>
#include <stdexcept>
#include <string>
#include <vector>

static_assert(int(hand::JOINT_COUNT) == XR_HAND_JOINT_COUNT_EXT && int(hand::WRIST) == XR_HAND_JOINT_WRIST_EXT && int(hand::THUMB_TIP) == XR_HAND_JOINT_THUMB_TIP_EXT &&
              int(hand::INDEX_TIP) == XR_HAND_JOINT_INDEX_TIP_EXT && int(hand::LITTLE_TIP) == XR_HAND_JOINT_LITTLE_TIP_EXT);

#define XR_FUNCS(X) \
    X(xrStringToPath) X(xrCreateActionSet) X(xrCreateAction) X(xrSuggestInteractionProfileBindings) X(xrCreateActionSpace) \
    X(xrAttachSessionActionSets) X(xrSyncActions) X(xrGetActionStateFloat) X(xrGetActionStateBoolean) X(xrGetActionStateVector2f) \
    X(xrLocateSpace) X(xrApplyHapticFeedback)
#define HAND_FUNCS(X) X(xrCreateHandTrackerEXT) X(xrDestroyHandTrackerEXT) X(xrLocateHandJointsEXT)

namespace {
#define DECLARE(name) PFN_##name name;
XR_FUNCS(DECLARE)
HAND_FUNCS(DECLARE)
XrInstance instance{};
XrActionSet set{};
XrPath sides[2]{};
XrAction grip, aim, trigger, squeeze, stick, stick_click, low, high, menu, haptic;
XrSpace grip_space[2]{}, aim_space[2]{};
XrHandTrackerEXT trackers[2]{};
gestures::BareHand bare_hands[2];

void check(XrResult result, const char* what) {
    if (XR_FAILED(result)) throw std::runtime_error(std::string("manettes, ") + what + " : erreur OpenXR " + std::to_string(result));
}
XrPath path(const std::string& text) {
    XrPath result{};
    check(xrStringToPath(instance, text.c_str(), &result), text.c_str());
    return result;
}
XrAction action(const char* name, XrActionType type) {
    XrActionCreateInfo info{XR_TYPE_ACTION_CREATE_INFO};
    strcpy_s(info.actionName, name);
    strcpy_s(info.localizedActionName, name);
    info.actionType = type;
    info.countSubactionPaths = 2;
    info.subactionPaths = sides;
    XrAction result{};
    check(xrCreateAction(set, &info, &result), name);
    return result;
}
cam::Mat4 to_matrix(const XrPosef& p) {
    return cam::pose(p.orientation.x, p.orientation.y, p.orientation.z, p.orientation.w, {p.position.x, p.position.y, p.position.z});
}
bool locate(XrSpace what, XrSpace space, XrTime time, cam::Mat4& out) {
    XrSpaceLocation location{XR_TYPE_SPACE_LOCATION};
    if (XR_FAILED(xrLocateSpace(what, space, time, &location))) return false;
    const auto valid = XR_SPACE_LOCATION_ORIENTATION_VALID_BIT | XR_SPACE_LOCATION_POSITION_VALID_BIT;
    if ((location.locationFlags & valid) != valid) return false;
    out = to_matrix(location.pose);
    return true;
}
}  // namespace

void openxr_hands::create(PFN_xrGetInstanceProcAddr get, XrInstance new_instance, XrSession session, bool hand_tracking) {
    instance = new_instance;
#define LOAD_XR(name) check(get(instance, #name, reinterpret_cast<PFN_xrVoidFunction*>(&name)), #name);
    XR_FUNCS(LOAD_XR)
    sides[0] = path("/user/hand/left");
    sides[1] = path("/user/hand/right");
    XrActionSetCreateInfo set_info{XR_TYPE_ACTION_SET_CREATE_INFO};
    strcpy_s(set_info.actionSetName, "jeu");
    strcpy_s(set_info.localizedActionSetName, "Stormworks");
    check(xrCreateActionSet(instance, &set_info, &set), "groupe d'actions");
    grip = action("main", XR_ACTION_TYPE_POSE_INPUT);
    aim = action("pointeur", XR_ACTION_TYPE_POSE_INPUT);
    trigger = action("gachette", XR_ACTION_TYPE_FLOAT_INPUT);
    squeeze = action("poignee", XR_ACTION_TYPE_FLOAT_INPUT);
    stick = action("stick", XR_ACTION_TYPE_VECTOR2F_INPUT);
    stick_click = action("clic_stick", XR_ACTION_TYPE_BOOLEAN_INPUT);
    low = action("bouton_bas", XR_ACTION_TYPE_BOOLEAN_INPUT);
    high = action("bouton_haut", XR_ACTION_TYPE_BOOLEAN_INPUT);
    menu = action("menu", XR_ACTION_TYPE_BOOLEAN_INPUT);
    haptic = action("vibration", XR_ACTION_TYPE_VIBRATION_OUTPUT);

    std::vector<XrActionSuggestedBinding> bindings;
    for (const std::string side : {"/user/hand/left", "/user/hand/right"}) {
        const bool left = side.back() == 't' && side.find("left") != std::string::npos;
        const auto bind = [&](XrAction what, const char* where) { bindings.push_back({what, path(side + where)}); };
        bind(grip, "/input/grip/pose");
        bind(aim, "/input/aim/pose");
        bind(trigger, "/input/trigger/value");
        bind(squeeze, "/input/squeeze/value");
        bind(stick, "/input/thumbstick");
        bind(stick_click, "/input/thumbstick/click");
        bind(low, left ? "/input/x/click" : "/input/a/click");
        bind(high, left ? "/input/y/click" : "/input/b/click");
        if (left) bind(menu, "/input/menu/click");
        bind(haptic, "/output/haptic");
    }
    XrInteractionProfileSuggestedBinding suggested{XR_TYPE_INTERACTION_PROFILE_SUGGESTED_BINDING};
    suggested.interactionProfile = path("/interaction_profiles/oculus/touch_controller");
    suggested.countSuggestedBindings = uint32_t(bindings.size());
    suggested.suggestedBindings = bindings.data();
    check(xrSuggestInteractionProfileBindings(instance, &suggested), "boutons");
    for (int i = 0; i < 2; ++i) {
        XrActionSpaceCreateInfo info{XR_TYPE_ACTION_SPACE_CREATE_INFO};
        info.subactionPath = sides[i];
        info.poseInActionSpace.orientation.w = 1;
        info.action = grip;
        check(xrCreateActionSpace(session, &info, &grip_space[i]), "espace main");
        info.action = aim;
        check(xrCreateActionSpace(session, &info, &aim_space[i]), "espace pointeur");
    }
    XrSessionActionSetsAttachInfo attach{XR_TYPE_SESSION_ACTION_SETS_ATTACH_INFO};
    attach.countActionSets = 1;
    attach.actionSets = &set;
    check(xrAttachSessionActionSets(session, &attach), "activation");

    trackers[0] = trackers[1] = XR_NULL_HANDLE;
    for (auto& bare : bare_hands) bare.forget();
    if (!hand_tracking) return;
    HAND_FUNCS(LOAD_XR)
    for (int i = 0; i < 2; ++i) {
        XrHandTrackerCreateInfoEXT info{XR_TYPE_HAND_TRACKER_CREATE_INFO_EXT};
        info.hand = i ? XR_HAND_RIGHT_EXT : XR_HAND_LEFT_EXT;
        info.handJointSet = XR_HAND_JOINT_SET_DEFAULT_EXT;
        if (XR_FAILED(xrCreateHandTrackerEXT(session, &info, &trackers[i]))) trackers[i] = XR_NULL_HANDLE;
    }
}

void openxr_hands::destroy() {
    for (auto& tracker : trackers) {
        if (tracker) xrDestroyHandTrackerEXT(tracker);
        tracker = XR_NULL_HANDLE;
    }
}

namespace {
bool read_joints(int side, XrSpace space, XrTime time, hand::Hand& hand) {
    if (!trackers[side]) return false;
    XrHandJointLocationEXT found[XR_HAND_JOINT_COUNT_EXT];
    XrHandJointLocationsEXT locations{XR_TYPE_HAND_JOINT_LOCATIONS_EXT, nullptr, XR_FALSE, XR_HAND_JOINT_COUNT_EXT, found};
    const XrHandJointsLocateInfoEXT info{XR_TYPE_HAND_JOINTS_LOCATE_INFO_EXT, nullptr, space, time};
    if (XR_FAILED(xrLocateHandJointsEXT(trackers[side], &info, &locations)) || !locations.isActive) return false;
    for (int j = 0; j < XR_HAND_JOINT_COUNT_EXT; ++j) {
        if (!(found[j].locationFlags & XR_SPACE_LOCATION_POSITION_VALID_BIT) || !(found[j].locationFlags & XR_SPACE_LOCATION_ORIENTATION_VALID_BIT)) return false;
        hand.joints[j] = to_matrix(found[j].pose);
    }
    hand.grip = to_matrix(found[XR_HAND_JOINT_PALM_EXT].pose);
    return true;
}
}  // namespace

hand::Pair openxr_hands::read(XrSession session, XrSpace space, XrTime time, const cam::Mat4& head, bool in_menu, bool tracked_fingers) {
    hand::Pair state;
    const XrActiveActionSet active{set, XR_NULL_PATH};
    XrActionsSyncInfo sync{XR_TYPE_ACTIONS_SYNC_INFO};
    sync.countActiveActionSets = 1;
    sync.activeActionSets = &active;
    if (xrSyncActions(session, &sync) != XR_SUCCESS) return state;  // casque pose, menu SteamVR ouvert...
    for (int i = 0; i < 2; ++i) {
        hand::Hand& hand = state[i];
        hand.visible = locate(grip_space[i], space, time, hand.grip) && locate(aim_space[i], space, time, hand.aim);
        // SteamVR confond parfois les deux poses (mains nues presentees comme des manettes, retour de veille). La
        // direction visee est alors celle du pouce. La remettre comme sur une vraie manette Quest : 60 degres plus bas.
        const cam::Mat4 between = cam::rigid_inverse(hand.grip) * hand.aim;
        if (hand.visible && std::abs(between.at(0, 3)) + std::abs(between.at(1, 3)) + std::abs(between.at(2, 3)) < 0.002 && between.at(2, 2) > 0.9999)
            hand.aim = hand.grip * cam::pose(-0.5, 0, 0, 0.8660254, {0, -0.067, -0.073});
        XrActionStateGetInfo info{XR_TYPE_ACTION_STATE_GET_INFO};
        info.subactionPath = sides[i];
        const auto number = [&](XrAction what) {
            info.action = what;
            XrActionStateFloat value{XR_TYPE_ACTION_STATE_FLOAT};
            return XR_SUCCEEDED(xrGetActionStateFloat(session, &info, &value)) && value.isActive ? value.currentState : 0.0f;
        };
        const auto pressed = [&](XrAction what) {
            info.action = what;
            XrActionStateBoolean value{XR_TYPE_ACTION_STATE_BOOLEAN};
            return XR_SUCCEEDED(xrGetActionStateBoolean(session, &info, &value)) && value.isActive && value.currentState;
        };
        hand.trigger = number(trigger);
        hand.squeeze = number(squeeze);
        hand.stick_click = pressed(stick_click);
        hand.low = pressed(low);
        hand.high = pressed(high);
        hand.menu = pressed(menu);
        info.action = stick;
        XrActionStateVector2f value{XR_TYPE_ACTION_STATE_VECTOR2F};
        if (XR_SUCCEEDED(xrGetActionStateVector2f(session, &info, &value)) && value.isActive) {
            hand.stick_x = value.currentState.x;
            hand.stick_y = value.currentState.y;
        }
        const cam::Mat4 held = hand.grip;
        hand.has_joints = read_joints(i, space, time, hand);
        if (hand.visible) {
            hand.grip = held;
            if (!hand.has_joints || !tracked_fingers) gestures::imagine_joints(hand, i == 0);
            bare_hands[i].forget();
        } else if (hand.has_joints) {
            hand.visible = hand.bare = true;
            bare_hands[i].use(hand, i == 0, head, in_menu);
        } else {
            bare_hands[i].forget();
        }
    }
    return state;
}

void openxr_hands::vibrate(XrSession session, int hand, float strength, float hertz, float lasts) {
    XrHapticVibration vibration{XR_TYPE_HAPTIC_VIBRATION, nullptr, XrDuration(lasts * 1e9), hertz > 0 ? hertz : XR_FREQUENCY_UNSPECIFIED, strength};
    XrHapticActionInfo info{XR_TYPE_HAPTIC_ACTION_INFO, nullptr, haptic, sides[hand]};
    xrApplyHapticFeedback(session, &info, reinterpret_cast<const XrHapticBaseHeader*>(&vibration));
}
