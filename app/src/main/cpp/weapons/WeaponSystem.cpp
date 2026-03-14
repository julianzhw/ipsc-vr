#include "WeaponSystem.h"

#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtx/quaternion.hpp>
#include <algorithm>
#include <cmath>

// ─────────────────────────────────────────────────────────────────────────────
// Division presets
// ─────────────────────────────────────────────────────────────────────────────

WeaponStats WeaponSystem::MakeStats(WeaponType type) {
    WeaponStats s{};
    s.type = type;

    switch (type) {
    case WeaponType::Production:
        s.name              = "Production Pistol";
        s.magazineCapacity  = 15;
        s.fireRate          = 6.0f;
        s.recoilAngle       = 3.5f;
        s.recoilRecoverySpeed = 12.0f;
        s.weight            = 0.95f;
        s.hasDotSight       = false;
        s.hasCompensator    = false;
        s.hasMagwell        = false;
        s.triggerPull        = 26.7f;   // ~6 lbs
        s.reloadDuration    = 1.8f;
        break;

    case WeaponType::Standard:
        s.name              = "Standard Pistol";
        s.magazineCapacity  = 17;
        s.fireRate          = 7.0f;
        s.recoilAngle       = 3.0f;
        s.recoilRecoverySpeed = 14.0f;
        s.weight            = 1.05f;
        s.hasDotSight       = false;
        s.hasCompensator    = false;
        s.hasMagwell        = true;
        s.triggerPull        = 20.0f;   // ~4.5 lbs
        s.reloadDuration    = 1.4f;
        break;

    case WeaponType::Open:
        s.name              = "Open Race Gun";
        s.magazineCapacity  = 21;
        s.fireRate          = 8.0f;
        s.recoilAngle       = 1.5f;
        s.recoilRecoverySpeed = 18.0f;
        s.weight            = 1.30f;
        s.hasDotSight       = true;
        s.hasCompensator    = true;
        s.hasMagwell        = true;
        s.triggerPull        = 13.3f;   // ~3 lbs
        s.reloadDuration    = 1.0f;
        break;
    }

    return s;
}

// ─────────────────────────────────────────────────────────────────────────────
// Initialisation
// ─────────────────────────────────────────────────────────────────────────────

void WeaponSystem::Initialize(WeaponType type) {
    stats_ = MakeStats(type);

    state_ = {};
    state_.currentAmmo        = stats_.magazineCapacity + 1; // +1 in chamber
    state_.magazinesRemaining = 4;
    state_.chamberLoaded      = true;
    state_.slideBack          = false;
}

// ─────────────────────────────────────────────────────────────────────────────
// Per-frame update
// ─────────────────────────────────────────────────────────────────────────────

void WeaponSystem::Update(float deltaTime) {
    // --- Recoil recovery ---
    if (state_.recoilCurrent > 0.0f) {
        float recovery = stats_.recoilRecoverySpeed * deltaTime;
        state_.recoilCurrent = std::max(0.0f, state_.recoilCurrent - recovery);
    }

    // --- Fire cooldown ---
    if (state_.fireCooldown > 0.0f) {
        state_.fireCooldown = std::max(0.0f, state_.fireCooldown - deltaTime);
    }

    // --- Reload sequence ---
    if (state_.isReloading) {
        state_.reloadTimer -= deltaTime;
        // TODO: at halfway (reloadTimer <= reloadDuration/2) → trigger mag_in sound
        if (state_.reloadTimer <= 0.0f) {
            CompleteReload();
        }
    }
}

// ─────────────────────────────────────────────────────────────────────────────
// Firing
// ─────────────────────────────────────────────────────────────────────────────

bool WeaponSystem::CanFire() const {
    if (state_.isReloading)      return false;
    if (state_.fireCooldown > 0) return false;
    if (!state_.chamberLoaded)   return false;
    if (state_.currentAmmo <= 0) return false;
    return true;
}

bool WeaponSystem::Fire() {
    if (!CanFire()) {
        // Dry fire — slide is already back or empty
        return false;
    }

    state_.currentAmmo--;
    state_.fireCooldown = 1.0f / stats_.fireRate;

    // Apply recoil
    float recoil = stats_.recoilAngle;
    if (stats_.hasCompensator) {
        recoil *= kCompensatorFactor;
    }
    state_.recoilCurrent = std::min(state_.recoilCurrent + recoil, kMaxRecoilDegrees);

    // Check if slide should lock back
    if (state_.currentAmmo <= 0) {
        state_.slideBack    = true;
        state_.chamberLoaded = false;
    }

    return true;
}

// ─────────────────────────────────────────────────────────────────────────────
// Reloading
// ─────────────────────────────────────────────────────────────────────────────

void WeaponSystem::StartReload() {
    if (state_.isReloading)          return;
    if (state_.magazinesRemaining <= 0) return;

    state_.isReloading = true;
    state_.reloadTimer = stats_.reloadDuration;
    // TODO: trigger mag_out sound
}

void WeaponSystem::CompleteReload() {
    state_.magazinesRemaining--;
    state_.currentAmmo   = stats_.magazineCapacity + 1; // full mag + 1 chambered
    state_.chamberLoaded = true;
    state_.slideBack     = false;
    state_.isReloading   = false;
    state_.reloadTimer   = 0.0f;
    // TODO: trigger slide_release sound
}

// ─────────────────────────────────────────────────────────────────────────────
// Spatial queries
// ─────────────────────────────────────────────────────────────────────────────

Transform WeaponSystem::GetWeaponTransform(const Transform& gripPose) const {
    Transform t = gripPose;

    // Apply recoil as a pitch-up rotation around the grip's local X axis
    if (state_.recoilCurrent > 0.0f) {
        float recoilRad = glm::radians(state_.recoilCurrent);
        glm::vec3 localRight = gripPose.orientation * glm::vec3(1.0f, 0.0f, 0.0f);
        glm::quat recoilRot  = glm::angleAxis(-recoilRad, localRight); // pitch up
        t.orientation = recoilRot * gripPose.orientation;
    }

    return t;
}

glm::vec3 WeaponSystem::GetMuzzlePosition(const Transform& gripPose) const {
    Transform wt = GetWeaponTransform(gripPose);

    glm::vec3 forward = wt.orientation * glm::vec3(0.0f, 0.0f, -1.0f);
    glm::vec3 up      = wt.orientation * glm::vec3(0.0f, 1.0f, 0.0f);

    return wt.position + forward * kBarrelLength + up * kBarrelUpOffset;
}

glm::vec3 WeaponSystem::GetEjectionPosition(const Transform& gripPose) const {
    Transform wt = GetWeaponTransform(gripPose);

    glm::vec3 forward = wt.orientation * glm::vec3(0.0f, 0.0f, -1.0f);
    glm::vec3 up      = wt.orientation * glm::vec3(0.0f, 1.0f, 0.0f);
    glm::vec3 right   = wt.orientation * glm::vec3(1.0f, 0.0f, 0.0f);

    return wt.position
         + forward * kEjectionForward
         + up      * kEjectionUp
         + right   * kEjectionRight;
}

Ray WeaponSystem::GetMuzzleRay(const Transform& gripPose) const {
    Transform wt = GetWeaponTransform(gripPose);

    Ray r;
    r.origin    = GetMuzzlePosition(gripPose);
    r.direction = glm::normalize(wt.orientation * glm::vec3(0.0f, 0.0f, -1.0f));
    return r;
}
