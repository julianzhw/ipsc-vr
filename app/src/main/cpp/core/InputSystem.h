// ─────────────────────────────────────────────────────────────────────────────
// InputSystem.h — Touch controller input via OpenXR actions
// ─────────────────────────────────────────────────────────────────────────────
#ifndef IPSC_VR_INPUTSYSTEM_H
#define IPSC_VR_INPUTSYSTEM_H

#include "Types.h"

#include <openxr/openxr.h>
#include <array>

namespace ipsc {

struct HandInputState {
    // Analog
    float     triggerValue = 0.0f;
    float     gripValue    = 0.0f;
    glm::vec2 thumbstick   = glm::vec2(0.0f);

    // Digital (current frame)
    bool triggerClicked = false;
    bool gripClicked    = false;
    bool aPressed       = false;
    bool bPressed       = false;
    bool xPressed       = false;
    bool yPressed       = false;
    bool menuPressed    = false;

    // "Just pressed" (rising edge this frame)
    bool triggerJustClicked = false;
    bool gripJustClicked    = false;
    bool aJustPressed       = false;
    bool bJustPressed       = false;
    bool xJustPressed       = false;
    bool yJustPressed       = false;
    bool menuJustPressed    = false;

    // Poses
    Transform aimPose;
    Transform gripPose;
    bool      aimValid  = false;
    bool      gripValid = false;
};

struct InputState {
    HandInputState hand[2]; // 0 = Left, 1 = Right

    const HandInputState& Left()  const { return hand[0]; }
    const HandInputState& Right() const { return hand[1]; }
};

class InputSystem {
public:
    InputSystem()  = default;
    ~InputSystem() = default;

    InputSystem(const InputSystem&) = delete;
    InputSystem& operator=(const InputSystem&) = delete;

    bool Initialize(XrInstance instance, XrSession session);
    void Shutdown();

    void Update(XrSession session, XrSpace baseSpace, XrTime time);

    const InputState& GetState()                const { return currentState_; }
    Ray               GetAimRay(Hand hand)      const;
    Transform         GetGripPose(Hand hand)    const;

    void TriggerHaptic(XrSession session, Hand hand,
                       float amplitude, float durationSeconds);

private:
    void CreateActions(XrInstance instance);
    void SuggestBindings(XrInstance instance);
    void CreateActionSpaces(XrSession session);

    XrActionSet actionSet_ = XR_NULL_HANDLE;

    // Actions — per-hand where applicable
    XrAction triggerAction_    = XR_NULL_HANDLE;
    XrAction gripAction_      = XR_NULL_HANDLE;
    XrAction thumbstickAction_ = XR_NULL_HANDLE;
    XrAction aButtonAction_   = XR_NULL_HANDLE;
    XrAction bButtonAction_   = XR_NULL_HANDLE;
    XrAction xButtonAction_   = XR_NULL_HANDLE;
    XrAction yButtonAction_   = XR_NULL_HANDLE;
    XrAction menuAction_      = XR_NULL_HANDLE;
    XrAction aimPoseAction_   = XR_NULL_HANDLE;
    XrAction gripPoseAction_  = XR_NULL_HANDLE;
    XrAction hapticAction_    = XR_NULL_HANDLE;

    // Hand subaction paths
    XrPath handPaths_[2] = {};

    // Action spaces (aim + grip per hand)
    XrSpace aimSpace_[2]  = {XR_NULL_HANDLE, XR_NULL_HANDLE};
    XrSpace gripSpace_[2] = {XR_NULL_HANDLE, XR_NULL_HANDLE};

    InputState currentState_  = {};
    InputState previousState_ = {};
};

} // namespace ipsc

#endif // IPSC_VR_INPUTSYSTEM_H
