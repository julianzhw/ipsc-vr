// ─────────────────────────────────────────────────────────────────────────────
// Types.h — Shared types, math helpers, logging for IPSC VR
// ─────────────────────────────────────────────────────────────────────────────
#ifndef IPSC_VR_TYPES_H
#define IPSC_VR_TYPES_H

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <android/log.h>
#include <openxr/openxr.h>

// ── Logging ──────────────────────────────────────────────────────────────────

#define LOG_TAG "IPSC_VR"
#define LOGI(...) __android_log_print(ANDROID_LOG_INFO,  LOG_TAG, __VA_ARGS__)
#define LOGW(...) __android_log_print(ANDROID_LOG_WARN,  LOG_TAG, __VA_ARGS__)
#define LOGE(...) __android_log_print(ANDROID_LOG_ERROR, LOG_TAG, __VA_ARGS__)

// ── OpenXR result checking ───────────────────────────────────────────────────

#define XR_CHECK(cmd)                                                         \
    do {                                                                      \
        XrResult _res = (cmd);                                                \
        if (XR_FAILED(_res)) {                                                \
            LOGE("XR_CHECK failed: %s = %d  [%s:%d]",                        \
                 #cmd, (int)_res, __FILE__, __LINE__);                        \
        }                                                                     \
    } while (0)

#define XR_CHECK_RET(cmd, ret)                                                \
    do {                                                                      \
        XrResult _res = (cmd);                                                \
        if (XR_FAILED(_res)) {                                                \
            LOGE("XR_CHECK failed: %s = %d  [%s:%d]",                        \
                 #cmd, (int)_res, __FILE__, __LINE__);                        \
            return (ret);                                                     \
        }                                                                     \
    } while (0)

namespace ipsc {

// ── Enums ────────────────────────────────────────────────────────────────────

enum class GameState {
    Menu,
    StageSelect,
    Countdown,
    Live,
    Review,
    Paused
};

enum class TargetType {
    PaperIPSC,
    NoShoot,
    SteelPopper,
    SteelPlate,
    Mover
};

enum class HitZone {
    Alpha,
    Charlie,
    Delta,
    Miss,
    NoShoot
};

enum class StageType {
    Standard,
    Classifier,
    SpeedShoot,
    VirginiaCount
};

enum class WeaponType {
    Pistol_Production,
    Pistol_Standard,
    Pistol_Open
};

enum class Division {
    Production,
    Standard,
    Open
};

enum class Hand {
    Left  = 0,
    Right = 1
};

// ── Constants ────────────────────────────────────────────────────────────────
// IPSC target zone dimensions (meters). Classic metric target.

namespace Constants {
    // A-zone (centre scoring box)
    constexpr float AZoneWidth  = 0.15f;   // 15 cm
    constexpr float AZoneHeight = 0.30f;   // 30 cm

    // C-zone (upper torso region)
    constexpr float CZoneWidth  = 0.30f;   // 30 cm
    constexpr float CZoneHeight = 0.40f;   // 40 cm

    // D-zone (full target silhouette)
    constexpr float DZoneWidth  = 0.40f;   // 40 cm
    constexpr float DZoneHeight = 0.60f;   // 60 cm

    // Full classic metric target height
    constexpr float TargetHeight = 0.75f;  // 75 cm

    constexpr float Gravity = -9.81f;

    // Hit-factor scoring
    constexpr int AlphaPoints  = 5;
    constexpr int CharliePoints = 3;
    constexpr int DeltaPoints  = 1;
    constexpr int MissPoints   = 0;
    constexpr int NoShootPenalty = -10;

    // Trigger threshold
    constexpr float TriggerClickThreshold = 0.9f;
    constexpr float GripClickThreshold    = 0.9f;
}

// ── Structs ──────────────────────────────────────────────────────────────────

struct Transform {
    glm::vec3 position    = glm::vec3(0.0f);
    glm::quat orientation = glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
    glm::vec3 scale       = glm::vec3(1.0f);

    glm::mat4 ToMatrix() const {
        glm::mat4 m = glm::translate(glm::mat4(1.0f), position);
        m *= glm::mat4_cast(orientation);
        m = glm::scale(m, scale);
        return m;
    }
};

struct Ray {
    glm::vec3 origin    = glm::vec3(0.0f);
    glm::vec3 direction = glm::vec3(0.0f, 0.0f, -1.0f);
};

struct RayHit {
    bool      hit      = false;
    float     distance = 0.0f;
    glm::vec3 point    = glm::vec3(0.0f);
    glm::vec3 normal   = glm::vec3(0.0f);
    int       targetId = -1;
};

struct Color {
    float r = 1.0f;
    float g = 1.0f;
    float b = 1.0f;
    float a = 1.0f;

    static Color White()           { return {1.0f, 1.0f, 1.0f, 1.0f}; }
    static Color Red()             { return {1.0f, 0.0f, 0.0f, 1.0f}; }
    static Color Green()           { return {0.0f, 1.0f, 0.0f, 1.0f}; }
    static Color Yellow()          { return {1.0f, 1.0f, 0.0f, 1.0f}; }
    static Color Alpha(float a)    { return {1.0f, 1.0f, 1.0f, a};    }
};

// ── Utility — XrPosef ↔ Transform conversions ───────────────────────────────

inline Transform FromXrPose(const XrPosef& pose) {
    Transform t;
    t.position    = glm::vec3(pose.position.x, pose.position.y, pose.position.z);
    t.orientation = glm::quat(pose.orientation.w, pose.orientation.x,
                              pose.orientation.y, pose.orientation.z);
    return t;
}

inline XrPosef ToXrPose(const Transform& t) {
    XrPosef pose{};
    pose.position    = {t.position.x, t.position.y, t.position.z};
    pose.orientation = {t.orientation.x, t.orientation.y,
                        t.orientation.z, t.orientation.w};
    return pose;
}

} // namespace ipsc

#endif // IPSC_VR_TYPES_H