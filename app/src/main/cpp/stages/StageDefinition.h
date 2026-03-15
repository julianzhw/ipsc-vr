#pragma once

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include <string>
#include <vector>

// ─────────────────────────────────────────────────────────────────────────────
// Stage definition types for IPSC/USPSA competition stages
// ─────────────────────────────────────────────────────────────────────────────

// Re-use the shared Transform from weapons module.
// TODO: move to core/Types.h once that file exists.
#ifndef IPSC_TRANSFORM_DEFINED
#define IPSC_TRANSFORM_DEFINED
struct Transform;  // forward — defined in WeaponSystem.h for now
#endif

// ─────────────────────────────────────────────────────────────────────────────
// Hit zones (per IPSC target scoring)
// ─────────────────────────────────────────────────────────────────────────────

enum class HitZone {
    Alpha,   // A-zone (5 points)
    Charlie, // C-zone (3 points)
    Delta,   // D-zone (1 point)
    Miss,    // miss (penalty)
    NoShoot, // hit on noshoot (penalty)
    Steel    // steel target hit
};

// ─────────────────────────────────────────────────────────────────────────────
// Target types
// ─────────────────────────────────────────────────────────────────────────────

enum class TargetType {
    PaperIPSC,
    NoShoot,
    SteelPopper,
    SteelPlate,
    Mover
};

// ─────────────────────────────────────────────────────────────────────────────
// Stage types (IPSC rulebook)
// ─────────────────────────────────────────────────────────────────────────────

enum class StageType {
    Standard,          // Comstock — unlimited rounds, scored by hit factor
    Classifier,        // IPSC classifier stage — scored against High Hit Factor
    SpeedShoot,        // All steel, timed
    VirginiaCount      // Fixed round count
};

// ─────────────────────────────────────────────────────────────────────────────
// TargetDef — definition of a single target placement
// ─────────────────────────────────────────────────────────────────────────────

struct TargetDef {
    int        id             = 0;
    TargetType type           = TargetType::PaperIPSC;
    glm::vec3  position       = glm::vec3(0.0f);
    glm::quat  orientation    = glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
    glm::vec3  scale          = glm::vec3(1.0f);
    bool       isRequired     = true;
    float      popperHeight   = 1.2f;    // steel poppers (~1.2 m)
    float      plateSize      = 0.2f;    // steel plate radius (m)
    float      moverSpeed     = 0.0f;    // m/s  (0 = stationary)
    float      moverRange     = 0.0f;    // total travel distance (m)
    int        requiredHits   = 2;       // 2 for paper, 1 for steel
    bool       partiallyExposed = false; // behind barricade / hard cover
};

// ─────────────────────────────────────────────────────────────────────────────
// ShootingBox — mandatory shooting position
// ─────────────────────────────────────────────────────────────────────────────

struct ShootingBox {
    glm::vec3 center = glm::vec3(0.0f);
    glm::vec3 size   = glm::vec3(1.0f, 0.0f, 1.0f); // width, (unused Y), depth
    int       boxNumber = 1;
};

// ─────────────────────────────────────────────────────────────────────────────
// WallDef — barrier / barricade geometry
// ─────────────────────────────────────────────────────────────────────────────

struct WallDef {
    glm::vec3 position    = glm::vec3(0.0f);
    glm::quat orientation = glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
    glm::vec3 size        = glm::vec3(1.0f, 2.0f, 0.1f); // width, height, thickness
};

// ─────────────────────────────────────────────────────────────────────────────
// StageDef — complete definition of one IPSC stage
// ─────────────────────────────────────────────────────────────────────────────

struct StageDef {
    std::string               id;
    std::string               name;
    StageType                 type        = StageType::Standard;
    int                       minRounds   = 0;
    int                       maxPoints   = 0;
    float                     parTime     = 0.0f;  // Virginia Count / timed stages
    float                     highHitFactor = 0.0f; // classifiers only
    float                     floorSize   = 20.0f;  // default floor size
    std::string               floorTexturePath;
    std::vector<TargetDef>    targets;
    std::vector<ShootingBox>  shootingBoxes;
    std::vector<WallDef>      walls;
    glm::vec3                 startPosition = glm::vec3(0.0f, 0.0f, 0.0f);
};

// ─────────────────────────────────────────────────────────────────────────────
// StageLibrary — registry of all built-in stages
// ─────────────────────────────────────────────────────────────────────────────

class StageLibrary {
public:
    StageLibrary() = default;

    void RegisterAll();

    const StageDef*              GetStage(const std::string& id) const;
    const std::vector<StageDef>& GetAllStages() const { return m_stages; }
    size_t                       GetStageCount() const { return m_stages.size(); }

private:
    // Individual stage builders
    StageDef MakeStdBay1()        const;
    StageDef MakeStdBay2()        const;
    StageDef MakeCM9907()         const;
    StageDef MakeCM1301()         const;
    StageDef MakeCM0502()         const;
    StageDef MakeSpeedBasic()     const;
    StageDef MakeSpeedAdvanced()  const;
    StageDef MakeVC12()           const;
    StageDef MakeVC18()           const;

    std::vector<StageDef> m_stages;
};
