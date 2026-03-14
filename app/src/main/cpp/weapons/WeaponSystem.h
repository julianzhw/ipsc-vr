#pragma once

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>
#include <string>

// ─────────────────────────────────────────────────────────────────────────────
// Forward types used throughout the weapons module.
// These will move to a shared header once more modules exist.
// ─────────────────────────────────────────────────────────────────────────────

struct Transform {
    glm::vec3 position{0.0f};
    glm::quat orientation{1.0f, 0.0f, 0.0f, 0.0f}; // w,x,y,z
};

struct Ray {
    glm::vec3 origin{0.0f};
    glm::vec3 direction{0.0f, 0.0f, -1.0f};
};

// ─────────────────────────────────────────────────────────────────────────────
// IPSC / USPSA division types
// ─────────────────────────────────────────────────────────────────────────────

enum class WeaponType {
    Production,
    Standard,
    Open
};

// ─────────────────────────────────────────────────────────────────────────────
// WeaponStats — immutable configuration for a given division
// ─────────────────────────────────────────────────────────────────────────────

struct WeaponStats {
    std::string name;
    WeaponType  type;
    int         magazineCapacity;       // rounds per magazine (not counting +1)
    float       fireRate;               // shots per second
    float       recoilAngle;            // degrees of muzzle rise per shot
    float       recoilRecoverySpeed;    // degrees per second recovered
    float       weight;                 // kg
    bool        hasDotSight;
    bool        hasCompensator;
    bool        hasMagwell;
    float       triggerPull;            // Newtons
    float       reloadDuration;         // seconds for full reload sequence
};

// ─────────────────────────────────────────────────────────────────────────────
// WeaponState — mutable runtime state
// ─────────────────────────────────────────────────────────────────────────────

struct WeaponState {
    int   currentAmmo        = 0;
    int   magazinesRemaining = 4;
    bool  slideBack          = false;
    bool  isReloading        = false;
    float reloadTimer        = 0.0f;
    float recoilCurrent      = 0.0f;   // current visual recoil offset (degrees)
    float fireCooldown       = 0.0f;
    bool  chamberLoaded      = true;
};

// ─────────────────────────────────────────────────────────────────────────────
// WeaponSystem
// ─────────────────────────────────────────────────────────────────────────────

class WeaponSystem {
public:
    void Initialize(WeaponType type);
    void Update(float deltaTime);

    bool CanFire() const;
    bool Fire();

    void StartReload();

    Ray       GetMuzzleRay(const Transform& gripPose) const;
    Transform GetWeaponTransform(const Transform& gripPose) const;
    glm::vec3 GetMuzzlePosition(const Transform& gripPose) const;
    glm::vec3 GetEjectionPosition(const Transform& gripPose) const;

    WeaponStats GetStats() const { return stats_; }
    WeaponState GetState() const { return state_; }

private:
    static WeaponStats MakeStats(WeaponType type);
    void CompleteReload();

    WeaponStats stats_{};
    WeaponState state_{};

    // Local-space offsets from grip pose (metres)
    static constexpr float kBarrelLength      = 0.14f;   // ~5.5 inches
    static constexpr float kBarrelUpOffset    = 0.04f;   // barrel sits above grip
    static constexpr float kEjectionRight     = 0.03f;   // ejection port offset
    static constexpr float kEjectionUp        = 0.06f;
    static constexpr float kEjectionForward   = 0.08f;
    static constexpr float kMaxRecoilDegrees  = 25.0f;   // cap on accumulated recoil
    static constexpr float kCompensatorFactor = 0.4f;    // 60 % reduction
};
