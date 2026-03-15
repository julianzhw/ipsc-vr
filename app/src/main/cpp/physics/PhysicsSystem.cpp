#include "PhysicsSystem.h"

#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtx/quaternion.hpp>
#include <algorithm>
#include <cmath>

namespace ipsc {

// ─────────────────────────────────────────────────────────────────────────────
// Initialisation
// ─────────────────────────────────────────────────────────────────────────────

void PhysicsSystem::Initialize() {
    targets_.clear();
    casings_.clear();
    currentStage_ = nullptr;
}

// ─────────────────────────────────────────────────────────────────────────────
// Stage loading
// ─────────────────────────────────────────────────────────────────────────────

void PhysicsSystem::LoadStage(const StageDef& stage) {
    currentStage_ = &stage;
    targets_.clear();
    casings_.clear();

    for (const auto& def : stage.targets) {
        TargetState ts;
        ts.id          = def.id;
        ts.type        = static_cast<TargetType>(def.type);
        ts.position    = def.position;
        ts.orientation = def.orientation;
        ts.scale       = def.scale;
        ts.isDown      = false;
        ts.popperFallAngle = 0.0f;
        ts.moverOffset = 0.0f;
        ts.moverDir    = 1.0f;
        ts.moverSpeed  = def.moverSpeed;
        ts.moverRange  = def.moverRange;
        targets_.push_back(ts);
    }
}

// ─────────────────────────────────────────────────────────────────────────────
// Per-frame update
// ─────────────────────────────────────────────────────────────────────────────

void PhysicsSystem::Update(float dt) {
    // --- Mover targets ---
    for (auto& t : targets_) {
        if (t.moverSpeed <= 0.0f || t.moverRange <= 0.0f) continue;
        if (t.isDown) continue;

        t.moverOffset += t.moverDir * t.moverSpeed * dt;

        if (t.moverOffset >= t.moverRange) {
            t.moverOffset = t.moverRange;
            t.moverDir = -1.0f;
        } else if (t.moverOffset <= 0.0f) {
            t.moverOffset = 0.0f;
            t.moverDir = 1.0f;
        }

        // Move along the target's local right axis
        glm::vec3 right = t.orientation * glm::vec3(1.0f, 0.0f, 0.0f);
        // Position is base + offset along right
        // We stored the original position during LoadStage, so compute from there
        // by keeping base position separate via moverOffset tracking.
        // The target's rendered position = original position + right * (moverOffset - moverRange/2)
        // Centre the oscillation around the definition position:
        float centred = t.moverOffset - t.moverRange * 0.5f;
        glm::vec3 basePos = t.position - right * (centred - t.moverDir * t.moverSpeed * dt);
        // Simpler: just accumulate positional delta
        t.position += right * (t.moverDir * t.moverSpeed * dt);
    }

    // --- Popper fall animation ---
    for (auto& t : targets_) {
        if (t.type != TargetType::SteelPopper) continue;
        if (!t.isDown) continue;
        if (t.popperFallAngle >= kPopperMaxAngle) continue;

        t.popperFallAngle += kPopperFallSpeed * dt;
        if (t.popperFallAngle > kPopperMaxAngle) {
            t.popperFallAngle = kPopperMaxAngle;
        }

        // Rotate around local X axis (falls backward)
        glm::vec3 localRight = glm::vec3(1.0f, 0.0f, 0.0f);
        float rad = glm::radians(t.popperFallAngle);
        t.orientation = glm::angleAxis(rad, localRight);
    }

    // --- Brass casings ---
    for (auto& c : casings_) {
        c.velocity.y += Constants::Gravity * dt;
        c.transform.position += c.velocity * dt;
        c.lifetime -= dt;

        // Spin around an arbitrary axis
        float spinRad = glm::radians(c.angularVel * dt);
        glm::quat spin = glm::angleAxis(spinRad, glm::normalize(glm::vec3(1.0f, 0.3f, 0.5f)));
        c.transform.orientation = spin * c.transform.orientation;
    }

    // Remove expired casings
    casings_.erase(
        std::remove_if(casings_.begin(), casings_.end(),
                       [](const BrassCasing& c) { return c.lifetime <= 0.0f; }),
        casings_.end());
}

// ─────────────────────────────────────────────────────────────────────────────
// Raycasting
// ─────────────────────────────────────────────────────────────────────────────

RayHit PhysicsSystem::RaycastTargets(const Ray& ray) const {
    RayHit closest;
    closest.distance = 1e30f;

    for (const auto& t : targets_) {
        if (t.isDown) continue;

        float tHit = 0.0f;
        glm::vec3 hitPt(0.0f);
        bool didHit = false;

        switch (t.type) {
        case TargetType::PaperIPSC:
        case TargetType::NoShoot:
        case TargetType::Mover: {
            float halfW = (Constants::DZoneWidth  * t.scale.x) * 0.5f;
            float halfH = (Constants::TargetHeight * t.scale.y) * 0.5f;
            didHit = RayVsRect(ray, t, halfW, halfH, tHit, hitPt);
            break;
        }
        case TargetType::SteelPopper: {
            float height = 1.2f * t.scale.y; // default popper height
            didHit = RayVsCylinder(ray, t, kPopperCylinderRadius * t.scale.x,
                                   height, tHit, hitPt);
            break;
        }
        case TargetType::SteelPlate: {
            float radius = 0.2f * t.scale.x; // default plate radius
            didHit = RayVsSphere(ray, t.position, radius, tHit, hitPt);
            break;
        }
        }

        if (didHit && tHit > 0.0f && tHit < closest.distance) {
            closest.hit      = true;
            closest.distance  = tHit;
            closest.point     = hitPt;
            closest.targetId  = t.id;
            // Normal approximation — face direction of the target
            closest.normal = t.orientation * glm::vec3(0.0f, 0.0f, 1.0f);
        }
    }

    if (!closest.hit) {
        closest.distance = 0.0f;
    }
    return closest;
}

// ─────────────────────────────────────────────────────────────────────────────
// Hit zone determination
// ─────────────────────────────────────────────────────────────────────────────

HitZone PhysicsSystem::DetermineHitZone(const TargetDef& target,
                                         const glm::vec3& hitPoint) const {
    if (target.type == TargetType::NoShoot) {
        return HitZone::NoShoot;
    }
    if (target.type == TargetType::SteelPopper ||
        target.type == TargetType::SteelPlate) {
        return HitZone::Alpha;
    }

    // Transform hit point into target local space
    glm::vec3 local = hitPoint - target.position;
    glm::quat invOri = glm::inverse(target.orientation);
    local = invOri * local;

    // Account for target scale
    local.x /= target.scale.x;
    local.y /= target.scale.y;

    float absX = std::abs(local.x);
    float absY = std::abs(local.y);

    // A-zone: centred rectangle
    if (absX <= Constants::AZoneWidth * 0.5f &&
        absY <= Constants::AZoneHeight * 0.5f) {
        return HitZone::Alpha;
    }

    // C-zone: larger rectangle
    if (absX <= Constants::CZoneWidth * 0.5f &&
        absY <= Constants::CZoneHeight * 0.5f) {
        return HitZone::Charlie;
    }

    // D-zone: full silhouette
    if (absX <= Constants::DZoneWidth * 0.5f &&
        absY <= Constants::DZoneHeight * 0.5f) {
        return HitZone::Delta;
    }

    return HitZone::Miss;
}

// ─────────────────────────────────────────────────────────────────────────────
// Popper knock-down
// ─────────────────────────────────────────────────────────────────────────────

void PhysicsSystem::KnockDownPopper(int targetId) {
    for (auto& t : targets_) {
        if (t.id == targetId && t.type == TargetType::SteelPopper) {
            t.isDown = true;
            break;
        }
    }
}

// ─────────────────────────────────────────────────────────────────────────────
// Brass casing spawning
// ─────────────────────────────────────────────────────────────────────────────

void PhysicsSystem::SpawnBrassCasing(const glm::vec3& pos,
                                      const glm::vec3& ejectionVel) {
    BrassCasing c;
    c.transform.position = pos;
    c.velocity   = ejectionVel;
    c.lifetime   = kCasingLifetime;
    c.angularVel = kCasingAngularSpeed;
    casings_.push_back(c);
}

// ─────────────────────────────────────────────────────────────────────────────
// Reset
// ─────────────────────────────────────────────────────────────────────────────

void PhysicsSystem::Reset() {
    targets_.clear();
    casings_.clear();

    if (currentStage_) {
        LoadStage(*currentStage_);
    }
}

// ─────────────────────────────────────────────────────────────────────────────
// Ray vs oriented rectangle (slab method in target local space)
// ─────────────────────────────────────────────────────────────────────────────

bool PhysicsSystem::RayVsRect(const Ray& ray, const TargetState& target,
                               float halfW, float halfH,
                               float& tOut, glm::vec3& hitOut) const {
    // Target face normal is local +Z
    glm::vec3 normal = target.orientation * glm::vec3(0.0f, 0.0f, 1.0f);
    float denom = glm::dot(normal, ray.direction);

    // Ray parallel to plane
    if (std::abs(denom) < 1e-6f) return false;

    // Plane intersection
    float t = glm::dot(target.position - ray.origin, normal) / denom;
    if (t < 0.0f) return false;

    glm::vec3 hitWorld = ray.origin + ray.direction * t;

    // Transform to target local space
    glm::vec3 local = glm::inverse(target.orientation) * (hitWorld - target.position);

    // Slab test in local XY
    if (std::abs(local.x) > halfW || std::abs(local.y) > halfH) {
        return false;
    }

    tOut   = t;
    hitOut = hitWorld;
    return true;
}

// ─────────────────────────────────────────────────────────────────────────────
// Ray vs cylinder (for steel poppers)
// ─────────────────────────────────────────────────────────────────────────────

bool PhysicsSystem::RayVsCylinder(const Ray& ray, const TargetState& target,
                                   float radius, float height,
                                   float& tOut, glm::vec3& hitOut) const {
    // Cylinder axis is target's local Y axis, base at target position
    glm::vec3 axis = target.orientation * glm::vec3(0.0f, 1.0f, 0.0f);
    glm::vec3 base = target.position;

    // Project ray into plane perpendicular to axis
    glm::vec3 oc = ray.origin - base;

    float dDotA  = glm::dot(ray.direction, axis);
    float ocDotA = glm::dot(oc, axis);

    glm::vec3 dPerp  = ray.direction - axis * dDotA;
    glm::vec3 ocPerp = oc - axis * ocDotA;

    float a = glm::dot(dPerp, dPerp);
    float b = 2.0f * glm::dot(dPerp, ocPerp);
    float c = glm::dot(ocPerp, ocPerp) - radius * radius;

    float disc = b * b - 4.0f * a * c;
    if (disc < 0.0f) return false;

    float sqrtDisc = std::sqrt(disc);
    float t1 = (-b - sqrtDisc) / (2.0f * a);
    float t2 = (-b + sqrtDisc) / (2.0f * a);

    // Check both intersections for height bounds
    for (float t : {t1, t2}) {
        if (t < 0.0f) continue;

        glm::vec3 p = ray.origin + ray.direction * t;
        float h = glm::dot(p - base, axis);

        if (h >= 0.0f && h <= height) {
            tOut   = t;
            hitOut = p;
            return true;
        }
    }

    return false;
}

// ─────────────────────────────────────────────────────────────────────────────
// Ray vs sphere (for steel plates)
// ─────────────────────────────────────────────────────────────────────────────

bool PhysicsSystem::RayVsSphere(const Ray& ray, const glm::vec3& center,
                                 float radius, float& tOut,
                                 glm::vec3& hitOut) const {
    glm::vec3 oc = ray.origin - center;

    float a = glm::dot(ray.direction, ray.direction);
    float b = 2.0f * glm::dot(oc, ray.direction);
    float c = glm::dot(oc, oc) - radius * radius;

    float disc = b * b - 4.0f * a * c;
    if (disc < 0.0f) return false;

    float sqrtDisc = std::sqrt(disc);
    float t = (-b - sqrtDisc) / (2.0f * a);

    if (t < 0.0f) {
        t = (-b + sqrtDisc) / (2.0f * a);
        if (t < 0.0f) return false;
    }

    tOut   = t;
    hitOut = ray.origin + ray.direction * t;
    return true;
}

} // namespace ipsc
