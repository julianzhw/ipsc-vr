#pragma once

#include "../core/Types.h"
#include "../stages/StageDefinition.h"

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>
#include <vector>

namespace ipsc {

// ─────────────────────────────────────────────────────────────────────────────
// BrassCasing — spent cartridge with simple ballistic motion
// ─────────────────────────────────────────────────────────────────────────────

struct BrassCasing {
    Transform transform;
    glm::vec3 velocity   = glm::vec3(0.0f);
    float     lifetime   = 0.0f;
    float     angularVel = 0.0f;
};

// ─────────────────────────────────────────────────────────────────────────────
// TargetState — runtime state for a placed target
// ─────────────────────────────────────────────────────────────────────────────

struct TargetState {
    int        id             = 0;
    TargetType type           = TargetType::PaperIPSC;
    glm::vec3  position       = glm::vec3(0.0f);
    glm::quat  orientation    = glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
    glm::vec3  scale          = glm::vec3(1.0f);
    bool       isDown         = false;
    float      popperFallAngle = 0.0f;
    float      moverOffset    = 0.0f;
    float      moverDir       = 1.0f;
    float      moverSpeed     = 0.0f;
    float      moverRange     = 0.0f;
};

// ─────────────────────────────────────────────────────────────────────────────
// PhysicsSystem
// ─────────────────────────────────────────────────────────────────────────────

class PhysicsSystem {
public:
    void Initialize();
    void LoadStage(const StageDef& stage);
    void Update(float dt);

    RayHit  RaycastTargets(const Ray& ray) const;
    HitZone DetermineHitZone(const TargetDef& target, const glm::vec3& hitPoint) const;

    void KnockDownPopper(int targetId);
    void SpawnBrassCasing(const glm::vec3& pos, const glm::vec3& ejectionVel);

    const std::vector<BrassCasing>&  GetBrassCasings()  const { return casings_; }
    const std::vector<TargetState>&  GetTargetStates()  const { return targets_; }

    void Reset();

private:
    // Ray intersection helpers
    bool RayVsRect(const Ray& ray, const TargetState& target,
                   float halfW, float halfH, float& tOut, glm::vec3& hitOut) const;
    bool RayVsCylinder(const Ray& ray, const TargetState& target,
                       float radius, float height, float& tOut, glm::vec3& hitOut) const;
    bool RayVsSphere(const Ray& ray, const glm::vec3& center,
                     float radius, float& tOut, glm::vec3& hitOut) const;

    std::vector<TargetState> targets_;
    std::vector<BrassCasing> casings_;

    // Stage definition cached for hit-zone lookups
    const StageDef* currentStage_ = nullptr;

    static constexpr float kCasingLifetime       = 3.0f;
    static constexpr float kPopperFallSpeed      = 180.0f;  // degrees per second
    static constexpr float kPopperMaxAngle       = 90.0f;
    static constexpr float kPopperCylinderRadius = 0.10f;   // ~20 cm diameter
    static constexpr float kCasingAngularSpeed   = 720.0f;  // degrees per second
};

} // namespace ipsc
