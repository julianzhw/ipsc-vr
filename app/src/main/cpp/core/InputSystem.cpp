// ─────────────────────────────────────────────────────────────────────────────
// InputSystem.cpp — Touch controller input via OpenXR actions
// ─────────────────────────────────────────────────────────────────────────────
#include "InputSystem.h"

#include <openxr/openxr.h>
#include <openxr/openxr_platform.h>
#include <cstring>
#include <vector>

namespace ipsc {

// ── Helpers ──────────────────────────────────────────────────────────────────

static XrAction CreateAction(XrActionSet actionSet, XrActionType type,
                              const char* name, const char* localizedName,
                              uint32_t subactionPathCount = 0,
                              const XrPath* subactionPaths = nullptr) {
    XrActionCreateInfo info{XR_TYPE_ACTION_CREATE_INFO};
    info.actionType           = type;
    info.countSubactionPaths  = subactionPathCount;
    info.subactionPaths       = subactionPaths;
    std::strncpy(info.actionName, name, XR_MAX_ACTION_NAME_SIZE);
    std::strncpy(info.localizedActionName, localizedName, XR_MAX_LOCALIZED_ACTION_NAME_SIZE);

    XrAction action = XR_NULL_HANDLE;
    XR_CHECK(xrCreateAction(actionSet, &info, &action));
    return action;
}

// ── Initialize ───────────────────────────────────────────────────────────────

bool InputSystem::Initialize(XrInstance instance, XrSession session) {
    // Hand subaction paths
    XR_CHECK_RET(xrStringToPath(instance, "/user/hand/left",  &handPaths_[0]), false);
    XR_CHECK_RET(xrStringToPath(instance, "/user/hand/right", &handPaths_[1]), false);

    // Create action set
    XrActionSetCreateInfo actionSetInfo{XR_TYPE_ACTION_SET_CREATE_INFO};
    std::strncpy(actionSetInfo.actionSetName, "gameplay", XR_MAX_ACTION_SET_NAME_SIZE);
    std::strncpy(actionSetInfo.localizedActionSetName, "Gameplay", XR_MAX_LOCALIZED_ACTION_SET_NAME_SIZE);
    actionSetInfo.priority = 0;
    XR_CHECK_RET(xrCreateActionSet(instance, &actionSetInfo, &actionSet_), false);

    CreateActions(instance);
    SuggestBindings(instance);
    CreateActionSpaces(session);

    // Attach action sets to session
    XrSessionActionSetsAttachInfo attachInfo{XR_TYPE_SESSION_ACTION_SETS_ATTACH_INFO};
    attachInfo.countActionSets = 1;
    attachInfo.actionSets      = &actionSet_;
    XR_CHECK_RET(xrAttachSessionActionSets(session, &attachInfo), false);

    LOGI("InputSystem initialized");
    return true;
}

// ── CreateActions ────────────────────────────────────────────────────────────

void InputSystem::CreateActions(XrInstance instance) {
    // Per-hand actions (use subaction paths)
    triggerAction_ = CreateAction(actionSet_, XR_ACTION_TYPE_FLOAT_INPUT,
                                   "trigger", "Trigger",
                                   2, handPaths_);

    gripAction_ = CreateAction(actionSet_, XR_ACTION_TYPE_FLOAT_INPUT,
                                "grip", "Grip",
                                2, handPaths_);

    thumbstickAction_ = CreateAction(actionSet_, XR_ACTION_TYPE_VECTOR2F_INPUT,
                                      "thumbstick", "Thumbstick",
                                      2, handPaths_);

    // A/B on right hand
    aButtonAction_ = CreateAction(actionSet_, XR_ACTION_TYPE_BOOLEAN_INPUT,
                                   "a_button", "A Button",
                                   1, &handPaths_[1]);

    bButtonAction_ = CreateAction(actionSet_, XR_ACTION_TYPE_BOOLEAN_INPUT,
                                   "b_button", "B Button",
                                   1, &handPaths_[1]);

    // X/Y on left hand
    xButtonAction_ = CreateAction(actionSet_, XR_ACTION_TYPE_BOOLEAN_INPUT,
                                   "x_button", "X Button",
                                   1, &handPaths_[0]);

    yButtonAction_ = CreateAction(actionSet_, XR_ACTION_TYPE_BOOLEAN_INPUT,
                                   "y_button", "Y Button",
                                   1, &handPaths_[0]);

    // Menu on left hand
    menuAction_ = CreateAction(actionSet_, XR_ACTION_TYPE_BOOLEAN_INPUT,
                                "menu", "Menu",
                                1, &handPaths_[0]);

    // Aim & grip poses (per hand)
    aimPoseAction_ = CreateAction(actionSet_, XR_ACTION_TYPE_POSE_INPUT,
                                   "aim_pose", "Aim Pose",
                                   2, handPaths_);

    gripPoseAction_ = CreateAction(actionSet_, XR_ACTION_TYPE_POSE_INPUT,
                                    "grip_pose", "Grip Pose",
                                    2, handPaths_);

    // Haptic output (per hand)
    hapticAction_ = CreateAction(actionSet_, XR_ACTION_TYPE_VIBRATION_OUTPUT,
                                  "haptic", "Haptic",
                                  2, handPaths_);
}

// ── SuggestBindings ──────────────────────────────────────────────────────────

void InputSystem::SuggestBindings(XrInstance instance) {
    auto pathOf = [&](const char* str) -> XrPath {
        XrPath p = XR_NULL_PATH;
        xrStringToPath(instance, str, &p);
        return p;
    };

    XrPath touchProfile = pathOf("/interaction_profiles/oculus/touch_controller");

    // clang-format off
    std::vector<XrActionSuggestedBinding> bindings = {
        // Trigger
        {triggerAction_,    pathOf("/user/hand/left/input/trigger/value")},
        {triggerAction_,    pathOf("/user/hand/right/input/trigger/value")},
        // Grip
        {gripAction_,      pathOf("/user/hand/left/input/squeeze/value")},
        {gripAction_,      pathOf("/user/hand/right/input/squeeze/value")},
        // Thumbstick
        {thumbstickAction_, pathOf("/user/hand/left/input/thumbstick")},
        {thumbstickAction_, pathOf("/user/hand/right/input/thumbstick")},
        // A/B (right hand)
        {aButtonAction_,   pathOf("/user/hand/right/input/a/click")},
        {bButtonAction_,   pathOf("/user/hand/right/input/b/click")},
        // X/Y (left hand)
        {xButtonAction_,   pathOf("/user/hand/left/input/x/click")},
        {yButtonAction_,   pathOf("/user/hand/left/input/y/click")},
        // Menu (left hand)
        {menuAction_,      pathOf("/user/hand/left/input/menu/click")},
        // Aim pose
        {aimPoseAction_,   pathOf("/user/hand/left/input/aim/pose")},
        {aimPoseAction_,   pathOf("/user/hand/right/input/aim/pose")},
        // Grip pose
        {gripPoseAction_,  pathOf("/user/hand/left/input/grip/pose")},
        {gripPoseAction_,  pathOf("/user/hand/right/input/grip/pose")},
        // Haptic
        {hapticAction_,    pathOf("/user/hand/left/output/haptic")},
        {hapticAction_,    pathOf("/user/hand/right/output/haptic")},
    };
    // clang-format on

    XrInteractionProfileSuggestedBinding suggestedBindings{
        XR_TYPE_INTERACTION_PROFILE_SUGGESTED_BINDING};
    suggestedBindings.interactionProfile     = touchProfile;
    suggestedBindings.countSuggestedBindings = (uint32_t)bindings.size();
    suggestedBindings.suggestedBindings      = bindings.data();

    XR_CHECK(xrSuggestInteractionProfileBindings(instance, &suggestedBindings));
    LOGI("Input bindings suggested for oculus/touch_controller_profile");
}

// ── CreateActionSpaces ───────────────────────────────────────────────────────

void InputSystem::CreateActionSpaces(XrSession session) {
    XrPosef identityPose{};
    identityPose.orientation = {0.0f, 0.0f, 0.0f, 1.0f};
    identityPose.position    = {0.0f, 0.0f, 0.0f};

    for (int h = 0; h < 2; h++) {
        // Aim space
        XrActionSpaceCreateInfo aimSpaceInfo{XR_TYPE_ACTION_SPACE_CREATE_INFO};
        aimSpaceInfo.action            = aimPoseAction_;
        aimSpaceInfo.subactionPath     = handPaths_[h];
        aimSpaceInfo.poseInActionSpace = identityPose;
        XR_CHECK(xrCreateActionSpace(session, &aimSpaceInfo, &aimSpace_[h]));

        // Grip space
        XrActionSpaceCreateInfo gripSpaceInfo{XR_TYPE_ACTION_SPACE_CREATE_INFO};
        gripSpaceInfo.action            = gripPoseAction_;
        gripSpaceInfo.subactionPath     = handPaths_[h];
        gripSpaceInfo.poseInActionSpace = identityPose;
        XR_CHECK(xrCreateActionSpace(session, &gripSpaceInfo, &gripSpace_[h]));
    }
}

// ── Update ───────────────────────────────────────────────────────────────────

void InputSystem::Update(XrSession session, XrSpace baseSpace, XrTime time) {
    // Save previous state for edge detection
    previousState_ = currentState_;

    // Sync action set
    XrActiveActionSet activeActionSet{};
    activeActionSet.actionSet     = actionSet_;
    activeActionSet.subactionPath = XR_NULL_PATH;

    XrActionsSyncInfo syncInfo{XR_TYPE_ACTIONS_SYNC_INFO};
    syncInfo.countActiveActionSets = 1;
    syncInfo.activeActionSets      = &activeActionSet;
    XR_CHECK(xrSyncActions(session, &syncInfo));

    // Helper lambdas
    auto getFloat = [&](XrAction action, int hand) -> float {
        XrActionStateGetInfo getInfo{XR_TYPE_ACTION_STATE_GET_INFO};
        getInfo.action        = action;
        getInfo.subactionPath = handPaths_[hand];
        XrActionStateFloat state{XR_TYPE_ACTION_STATE_FLOAT};
        xrGetActionStateFloat(session, &getInfo, &state);
        return state.isActive ? state.currentState : 0.0f;
    };

    auto getVec2 = [&](XrAction action, int hand) -> glm::vec2 {
        XrActionStateGetInfo getInfo{XR_TYPE_ACTION_STATE_GET_INFO};
        getInfo.action        = action;
        getInfo.subactionPath = handPaths_[hand];
        XrActionStateVector2f state{XR_TYPE_ACTION_STATE_VECTOR2F};
        xrGetActionStateVector2f(session, &getInfo, &state);
        return state.isActive ? glm::vec2(state.currentState.x, state.currentState.y)
                              : glm::vec2(0.0f);
    };

    auto getBool = [&](XrAction action, int hand) -> bool {
        XrActionStateGetInfo getInfo{XR_TYPE_ACTION_STATE_GET_INFO};
        getInfo.action        = action;
        getInfo.subactionPath = handPaths_[hand];
        XrActionStateBoolean state{XR_TYPE_ACTION_STATE_BOOLEAN};
        xrGetActionStateBoolean(session, &getInfo, &state);
        return state.isActive && state.currentState;
    };

    // Read state per hand
    for (int h = 0; h < 2; h++) {
        auto& hs = currentState_.hand[h];

        // Analog
        hs.triggerValue = getFloat(triggerAction_, h);
        hs.gripValue    = getFloat(gripAction_, h);
        hs.thumbstick   = getVec2(thumbstickAction_, h);

        // Digital with threshold
        hs.triggerClicked = (hs.triggerValue >= Constants::TriggerClickThreshold);
        hs.gripClicked    = (hs.gripValue >= Constants::GripClickThreshold);

        // Buttons — A/B only on right, X/Y only on left, menu on left
        if (h == 1) { // Right
            hs.aPressed = getBool(aButtonAction_, h);
            hs.bPressed = getBool(bButtonAction_, h);
            hs.xPressed = false;
            hs.yPressed = false;
            hs.menuPressed = false;
        } else { // Left
            hs.aPressed = false;
            hs.bPressed = false;
            hs.xPressed = getBool(xButtonAction_, h);
            hs.yPressed = getBool(yButtonAction_, h);
            hs.menuPressed = getBool(menuAction_, h);
        }

        // Poses
        XrSpaceLocation aimLoc{XR_TYPE_SPACE_LOCATION};
        xrLocateSpace(aimSpace_[h], baseSpace, time, &aimLoc);
        hs.aimValid = (aimLoc.locationFlags &
                       (XR_SPACE_LOCATION_POSITION_VALID_BIT |
                        XR_SPACE_LOCATION_ORIENTATION_VALID_BIT)) != 0;
        if (hs.aimValid) {
            hs.aimPose = FromXrPose(aimLoc.pose);
        }

        XrSpaceLocation gripLoc{XR_TYPE_SPACE_LOCATION};
        xrLocateSpace(gripSpace_[h], baseSpace, time, &gripLoc);
        hs.gripValid = (gripLoc.locationFlags &
                        (XR_SPACE_LOCATION_POSITION_VALID_BIT |
                         XR_SPACE_LOCATION_ORIENTATION_VALID_BIT)) != 0;
        if (hs.gripValid) {
            hs.gripPose = FromXrPose(gripLoc.pose);
        }

        // Rising-edge ("just pressed") detection
        const auto& prev = previousState_.hand[h];
        hs.triggerJustClicked = hs.triggerClicked && !prev.triggerClicked;
        hs.gripJustClicked    = hs.gripClicked    && !prev.gripClicked;
        hs.aJustPressed       = hs.aPressed       && !prev.aPressed;
        hs.bJustPressed       = hs.bPressed       && !prev.bPressed;
        hs.xJustPressed       = hs.xPressed       && !prev.xPressed;
        hs.yJustPressed       = hs.yPressed       && !prev.yPressed;
        hs.menuJustPressed    = hs.menuPressed     && !prev.menuPressed;
    }
}

// ── GetAimRay ────────────────────────────────────────────────────────────────

Ray InputSystem::GetAimRay(Hand hand) const {
    const auto& hs = currentState_.hand[(int)hand];
    Ray ray;
    ray.origin    = hs.aimPose.position;
    // Aim direction is forward (-Z in OpenXR) rotated by the controller orientation
    ray.direction = hs.aimPose.orientation * glm::vec3(0.0f, 0.0f, -1.0f);
    return ray;
}

// ── GetGripPose ──────────────────────────────────────────────────────────────

Transform InputSystem::GetGripPose(Hand hand) const {
    return currentState_.hand[(int)hand].gripPose;
}

// ── TriggerHaptic ────────────────────────────────────────────────────────────

void InputSystem::TriggerHaptic(XrSession session, Hand hand,
                                 float amplitude, float durationSeconds) {
    XrHapticActionInfo hapticInfo{XR_TYPE_HAPTIC_ACTION_INFO};
    hapticInfo.action        = hapticAction_;
    hapticInfo.subactionPath = handPaths_[(int)hand];

    XrHapticVibration vibration{XR_TYPE_HAPTIC_VIBRATION};
    vibration.amplitude = amplitude;
    vibration.duration  = static_cast<XrDuration>(durationSeconds * 1e9); // nanoseconds
    vibration.frequency = XR_FREQUENCY_UNSPECIFIED;

    XR_CHECK(xrApplyHapticFeedback(session, &hapticInfo,
                                    reinterpret_cast<const XrHapticBaseHeader*>(&vibration)));
}

// ── Shutdown ─────────────────────────────────────────────────────────────────

void InputSystem::Shutdown() {
    for (int h = 0; h < 2; h++) {
        if (aimSpace_[h] != XR_NULL_HANDLE) {
            xrDestroySpace(aimSpace_[h]);
            aimSpace_[h] = XR_NULL_HANDLE;
        }
        if (gripSpace_[h] != XR_NULL_HANDLE) {
            xrDestroySpace(gripSpace_[h]);
            gripSpace_[h] = XR_NULL_HANDLE;
        }
    }
    // XrActions and XrActionSets are destroyed with the instance
    LOGI("InputSystem shut down");
}

} // namespace ipsc
