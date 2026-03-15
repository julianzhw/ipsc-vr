// ─────────────────────────────────────────────────────────────────────────────
// StageDefinition.cpp — Built-in IPSC/USPSA stage definitions
// ─────────────────────────────────────────────────────────────────────────────

#include "StageDefinition.h"

#include <cmath>

// ─────────────────────────────────────────────────────────────────────────────
// Helper — target factory functions
// ─────────────────────────────────────────────────────────────────────────────

namespace {

int g_nextId = 1;

void ResetIdCounter() { g_nextId = 1; }

// All targets are downrange (+Z), so rotate 180° around Y to face the player
static const glm::quat kFacePlayer = glm::quat(glm::vec3(0.0f, glm::pi<float>(), 0.0f));

TargetDef PaperTarget(glm::vec3 pos, bool partiallyExposed = false) {
    TargetDef t;
    t.id              = g_nextId++;
    t.type            = TargetType::PaperIPSC;
    t.position        = pos;
    t.orientation     = kFacePlayer;
    t.scale           = glm::vec3(0.40f, 0.75f, 1.0f); // IPSC classic metric target
    t.requiredHits    = 2;
    t.isRequired      = true;
    t.partiallyExposed = partiallyExposed;
    return t;
}

TargetDef NoShootTarget(glm::vec3 pos) {
    TargetDef t;
    t.id              = g_nextId++;
    t.type            = TargetType::NoShoot;
    t.position        = pos;
    t.orientation     = kFacePlayer;
    t.scale           = glm::vec3(0.40f, 0.75f, 1.0f);
    t.requiredHits    = 0;
    t.isRequired      = false;
    return t;
}

TargetDef SteelPopper(glm::vec3 pos, float height = 1.2f) {
    TargetDef t;
    t.id              = g_nextId++;
    t.type            = TargetType::SteelPopper;
    t.position        = pos;
    t.popperHeight    = height;
    t.scale           = glm::vec3(0.20f, height, 0.20f); // cylinder dimensions
    t.requiredHits    = 1;
    t.isRequired      = true;
    return t;
}

TargetDef SteelPlate(glm::vec3 pos, float radius = 0.2f) {
    TargetDef t;
    t.id              = g_nextId++;
    t.type            = TargetType::SteelPlate;
    t.position        = pos;
    t.plateSize       = radius;
    t.scale           = glm::vec3(radius * 2.0f); // sphere diameter
    t.requiredHits    = 1;
    t.isRequired      = true;
    return t;
}

TargetDef MoverTarget(glm::vec3 pos, float speed, float range) {
    TargetDef t;
    t.id              = g_nextId++;
    t.type            = TargetType::Mover;
    t.position        = pos;
    t.orientation     = kFacePlayer;
    t.scale           = glm::vec3(0.40f, 0.75f, 1.0f);
    t.moverSpeed      = speed;
    t.moverRange      = range;
    t.requiredHits    = 2;
    t.isRequired      = true;
    return t;
}

ShootingBox MakeBox(glm::vec3 center, int number,
                    glm::vec3 size = glm::vec3(1.0f, 0.0f, 1.0f)) {
    ShootingBox b;
    b.center    = center;
    b.size      = size;
    b.boxNumber = number;
    return b;
}

WallDef MakeWall(glm::vec3 pos, glm::vec3 size,
                 float yawDegrees = 0.0f) {
    WallDef w;
    w.position    = pos;
    w.size        = size;
    float halfRad = glm::radians(yawDegrees * 0.5f);
    w.orientation = glm::quat(std::cos(halfRad), 0.0f, std::sin(halfRad), 0.0f);
    return w;
}

} // anonymous namespace

// ─────────────────────────────────────────────────────────────────────────────
// RegisterAll / GetStage
// ─────────────────────────────────────────────────────────────────────────────

void StageLibrary::RegisterAll() {
    m_stages.clear();
    m_stages.push_back(MakeStdBay1());
    m_stages.push_back(MakeStdBay2());
    m_stages.push_back(MakeCM9907());
    m_stages.push_back(MakeCM1301());
    m_stages.push_back(MakeCM0502());
    m_stages.push_back(MakeSpeedBasic());
    m_stages.push_back(MakeSpeedAdvanced());
    m_stages.push_back(MakeVC12());
    m_stages.push_back(MakeVC18());
}

const StageDef* StageLibrary::GetStage(const std::string& id) const {
    for (auto& s : m_stages) {
        if (s.id == id) return &s;
    }
    return nullptr;
}

// ─────────────────────────────────────────────────────────────────────────────
// std_bay1 — Steel & Paper Mix  (Standard, ~18 rounds min)
//
// Layout:  3 shooting boxes in a line (left to right).
//          6 paper targets + 4 steel poppers, 2 no-shoots.
//          2 barricade walls at box 1 and box 3.
// ─────────────────────────────────────────────────────────────────────────────

StageDef StageLibrary::MakeStdBay1() const {
    ResetIdCounter();
    StageDef s;
    s.id   = "std_bay1";
    s.name = "Steel & Paper Mix";
    s.type = StageType::Standard;

    // Targets — paper (6 × 2 hits = 12) + steel (4 × 1 hit = 4) → 16 min rounds
    // But stage described as ~18 min rounds; 2 extra shots for partial targets.
    // maxPoints = 6*10 + 4*5 = 80
    s.minRounds = 0;  // Comstock — no fixed round count
    s.maxPoints = 80;

    // Paper targets (distances 10-20 m downrange = +Z)
    s.targets.push_back(PaperTarget({-3.0f, 1.5f, 12.0f}));
    s.targets.push_back(PaperTarget({-1.5f, 1.5f, 15.0f}, true));  // partial
    s.targets.push_back(PaperTarget({ 0.0f, 1.5f, 10.0f}));
    s.targets.push_back(PaperTarget({ 1.5f, 1.5f, 18.0f}, true));  // partial
    s.targets.push_back(PaperTarget({ 3.0f, 1.5f, 14.0f}));
    s.targets.push_back(PaperTarget({ 5.0f, 1.5f, 12.0f}));

    // Steel poppers (scattered among paper)
    s.targets.push_back(SteelPopper({-2.0f, 0.6f, 11.0f}));
    s.targets.push_back(SteelPopper({ 0.5f, 0.6f, 13.0f}));
    s.targets.push_back(SteelPopper({ 2.5f, 0.6f, 16.0f}));
    s.targets.push_back(SteelPopper({ 4.0f, 0.6f, 10.0f}));

    // No-shoot targets (overlapping paper)
    s.targets.push_back(NoShootTarget({-1.0f, 1.5f, 14.5f}));
    s.targets.push_back(NoShootTarget({ 2.0f, 1.5f, 17.5f}));

    // Shooting boxes (1 m × 1 m, spread left to right)
    s.shootingBoxes.push_back(MakeBox({-3.0f, 0.0f, 0.0f}, 1));
    s.shootingBoxes.push_back(MakeBox({ 0.0f, 0.0f, 0.0f}, 2));
    s.shootingBoxes.push_back(MakeBox({ 3.0f, 0.0f, 0.0f}, 3));

    // Barricade walls at box 1 (left) and box 3 (right)
    s.walls.push_back(MakeWall({-4.0f, 1.0f, 3.0f}, {1.2f, 2.4f, 0.1f}));
    s.walls.push_back(MakeWall({ 4.0f, 1.0f, 3.0f}, {1.2f, 2.4f, 0.1f}));

    // Additional barricades to create shooting positions
    s.walls.push_back(MakeWall({-2.0f, 1.0f, 5.0f}, {0.1f, 2.4f, 2.0f}, 15.0f));
    s.walls.push_back(MakeWall({ 2.0f, 1.0f, 5.0f}, {0.1f, 2.4f, 2.0f}, -15.0f));

    // Back wall
    s.walls.push_back(MakeWall({0.0f, 1.0f, 25.0f}, {12.0f, 2.4f, 0.1f}));

    s.startPosition = {0.0f, 0.0f, -1.0f};
    return s;
}

// ─────────────────────────────────────────────────────────────────────────────
// std_bay2 — The Funnel  (Standard + Mover, ~16 rounds min)
//
// Layout:  2 shooting boxes in a funnel (V-shape approach).
//          5 paper targets, 1 mover, 2 steel poppers, 1 no-shoot.
//          Walls forming a funnel opening.
// ─────────────────────────────────────────────────────────────────────────────

StageDef StageLibrary::MakeStdBay2() const {
    ResetIdCounter();
    StageDef s;
    s.id   = "std_bay2";
    s.name = "The Funnel";
    s.type = StageType::Standard;

    // 5 paper (10 hits) + 2 steel (2 hits) + 1 mover (2 hits) = 14 min rounds
    // maxPoints = 5*10 + 2*5 + 1*10 = 70
    s.minRounds = 0;
    s.maxPoints = 70;

    // Paper targets
    s.targets.push_back(PaperTarget({-2.0f, 1.5f, 15.0f}));
    s.targets.push_back(PaperTarget({-4.0f, 1.5f, 18.0f}, true));
    s.targets.push_back(PaperTarget({ 0.0f, 1.5f, 20.0f}));
    s.targets.push_back(PaperTarget({ 3.0f, 1.5f, 16.0f}));
    s.targets.push_back(PaperTarget({ 5.0f, 1.5f, 22.0f}, true));

    // Mover — traverses 3 m at 1.5 m/s across the back
    s.targets.push_back(MoverTarget({0.0f, 1.5f, 25.0f}, 1.5f, 3.0f));

    // Steel poppers flanking the funnel
    s.targets.push_back(SteelPopper({-5.0f, 0.6f, 12.0f}));
    s.targets.push_back(SteelPopper({ 6.0f, 0.6f, 12.0f}));

    // No-shoot near center paper
    s.targets.push_back(NoShootTarget({0.5f, 1.5f, 19.5f}));

    // Shooting boxes
    s.shootingBoxes.push_back(MakeBox({-2.0f, 0.0f, 0.0f}, 1));
    s.shootingBoxes.push_back(MakeBox({ 2.0f, 0.0f, 0.0f}, 2));

    // Funnel walls (angled inward)
    s.walls.push_back(MakeWall({-3.5f, 1.0f, 5.0f}, {2.0f, 2.4f, 0.1f},  20.0f));
    s.walls.push_back(MakeWall({ 3.5f, 1.0f, 5.0f}, {2.0f, 2.4f, 0.1f}, -20.0f));
    // Back wall with window
    s.walls.push_back(MakeWall({ 0.0f, 1.0f, 8.0f}, {3.0f, 2.4f, 0.1f}));

    s.startPosition = {0.0f, 0.0f, -1.0f};
    return s;
}

// ─────────────────────────────────────────────────────────────────────────────
// cm9907 — CM99-07 Steel Curtain  (Classifier, 6 rounds)
//
// Classic steel-only classifier. 6 steel plates at 7-10 m in a line.
// Shooter stands in a single box, draws, and engages all 6.
// HHF ~7.5 (top shooters sub-3 s → 30/3 ≈ 10; GM floor ~7.5).
// ─────────────────────────────────────────────────────────────────────────────

StageDef StageLibrary::MakeCM9907() const {
    ResetIdCounter();
    StageDef s;
    s.id            = "cm9907";
    s.name          = "CM99-07 Steel Curtain";
    s.type          = StageType::Classifier;
    s.minRounds     = 6;
    s.maxPoints     = 30;  // 6 steel × 5 pts
    s.highHitFactor = 7.5f;

    // 6 steel plates in a row at ~8 m, spaced 0.7 m apart
    float startX = -1.75f;
    for (int i = 0; i < 6; ++i) {
        s.targets.push_back(SteelPlate(
            {startX + i * 0.7f, 1.3f, 8.0f}, 0.15f));
    }

    s.shootingBoxes.push_back(MakeBox({0.0f, 0.0f, 0.0f}, 1));

    s.startPosition = {0.0f, 0.0f, 0.0f};
    return s;
}

// ─────────────────────────────────────────────────────────────────────────────
// cm1301 — CM13-01 Front Sight  (Classifier, 6 rounds)
//
// 3 paper targets at close range (7 m), 2 hits each.
// Single shooting box. HHF ~8.0.
// ─────────────────────────────────────────────────────────────────────────────

StageDef StageLibrary::MakeCM1301() const {
    ResetIdCounter();
    StageDef s;
    s.id            = "cm1301";
    s.name          = "CM13-01 Front Sight";
    s.type          = StageType::Classifier;
    s.minRounds     = 6;
    s.maxPoints     = 30;  // 3 paper × 2 hits × 5 pts
    s.highHitFactor = 8.0f;

    // 3 paper targets in a tight row at 7 m
    s.targets.push_back(PaperTarget({-1.0f, 1.5f, 7.0f}));
    s.targets.push_back(PaperTarget({ 0.0f, 1.5f, 7.0f}));
    s.targets.push_back(PaperTarget({ 1.0f, 1.5f, 7.0f}));

    s.shootingBoxes.push_back(MakeBox({0.0f, 0.0f, 0.0f}, 1));

    s.startPosition = {0.0f, 0.0f, 0.0f};
    return s;
}

// ─────────────────────────────────────────────────────────────────────────────
// cm0502 — CM05-02 Five to Go  (Classifier, 10 rounds)
//
// 5 paper targets at increasing distances (7-15 m), 2 hits each.
// Single shooting box. HHF ~6.5.
// ─────────────────────────────────────────────────────────────────────────────

StageDef StageLibrary::MakeCM0502() const {
    ResetIdCounter();
    StageDef s;
    s.id            = "cm0502";
    s.name          = "CM05-02 Five to Go";
    s.type          = StageType::Classifier;
    s.minRounds     = 10;
    s.maxPoints     = 50;  // 5 paper × 2 hits × 5 pts
    s.highHitFactor = 6.5f;

    // 5 paper targets fanning out at 7, 9, 11, 13, 15 m
    s.targets.push_back(PaperTarget({-2.0f, 1.5f,  7.0f}));
    s.targets.push_back(PaperTarget({-1.0f, 1.5f,  9.0f}));
    s.targets.push_back(PaperTarget({ 0.0f, 1.5f, 11.0f}));
    s.targets.push_back(PaperTarget({ 1.0f, 1.5f, 13.0f}));
    s.targets.push_back(PaperTarget({ 2.0f, 1.5f, 15.0f}));

    s.shootingBoxes.push_back(MakeBox({0.0f, 0.0f, 0.0f}, 1));

    s.startPosition = {0.0f, 0.0f, 0.0f};
    return s;
}

// ─────────────────────────────────────────────────────────────────────────────
// speed_basic — Speed Shoot Basic  (12 rounds)
//
// 6 steel plates in two rows of 3 at 10 m and 12 m.
// Single box, pure speed stage.
// ─────────────────────────────────────────────────────────────────────────────

StageDef StageLibrary::MakeSpeedBasic() const {
    ResetIdCounter();
    StageDef s;
    s.id        = "speed_basic";
    s.name      = "Speed Shoot Basic";
    s.type      = StageType::SpeedShoot;
    s.minRounds = 0;
    s.maxPoints = 60;  // 12 steel × 5 pts (one hit each, but 12 plates total)

    // Wait — 12 rounds means 12 plates at 1 hit each.
    // Front row: 6 plates at 10 m
    for (int i = 0; i < 6; ++i) {
        s.targets.push_back(SteelPlate(
            {-2.5f + i * 1.0f, 1.3f, 10.0f}, 0.2f));
    }
    // Back row: 6 plates at 12 m
    for (int i = 0; i < 6; ++i) {
        s.targets.push_back(SteelPlate(
            {-2.5f + i * 1.0f, 1.3f, 12.0f}, 0.15f));  // smaller plates further
    }

    s.shootingBoxes.push_back(MakeBox({0.0f, 0.0f, 0.0f}, 1));

    s.startPosition = {0.0f, 0.0f, 0.0f};
    return s;
}

// ─────────────────────────────────────────────────────────────────────────────
// speed_advanced — Speed Shoot Advanced  (~16 rounds)
//
// 8 steel poppers + 4 steel plates at varying distances (8-18 m).
// 2 shooting boxes, walls between them.
// ─────────────────────────────────────────────────────────────────────────────

StageDef StageLibrary::MakeSpeedAdvanced() const {
    ResetIdCounter();
    StageDef s;
    s.id        = "speed_advanced";
    s.name      = "Speed Shoot Advanced";
    s.type      = StageType::SpeedShoot;
    s.minRounds = 0;
    s.maxPoints = 60;  // 12 steel × 5 pts (but ~16 rounds to account for misses)

    // Steel poppers (8) — scattered at 8-15 m
    s.targets.push_back(SteelPopper({-4.0f, 0.6f,  8.0f}));
    s.targets.push_back(SteelPopper({-2.5f, 0.6f, 10.0f}));
    s.targets.push_back(SteelPopper({-1.0f, 0.6f, 12.0f}));
    s.targets.push_back(SteelPopper({ 0.5f, 0.6f,  9.0f}));
    s.targets.push_back(SteelPopper({ 2.0f, 0.6f, 14.0f}));
    s.targets.push_back(SteelPopper({ 3.5f, 0.6f, 11.0f}));
    s.targets.push_back(SteelPopper({ 5.0f, 0.6f, 15.0f}));
    s.targets.push_back(SteelPopper({-3.0f, 0.6f, 13.0f}));

    // Steel plates (4) — further back at 16-18 m, smaller targets
    s.targets.push_back(SteelPlate({-2.0f, 1.3f, 16.0f}, 0.15f));
    s.targets.push_back(SteelPlate({ 0.0f, 1.3f, 18.0f}, 0.12f));
    s.targets.push_back(SteelPlate({ 2.0f, 1.3f, 17.0f}, 0.15f));
    s.targets.push_back(SteelPlate({ 4.0f, 1.3f, 16.0f}, 0.12f));

    // 2 shooting boxes
    s.shootingBoxes.push_back(MakeBox({-2.5f, 0.0f, 0.0f}, 1));
    s.shootingBoxes.push_back(MakeBox({ 2.5f, 0.0f, 0.0f}, 2));

    // Divider wall between boxes
    s.walls.push_back(MakeWall({0.0f, 1.0f, 2.0f}, {0.1f, 2.4f, 2.0f}));

    s.startPosition = {-2.5f, 0.0f, -1.0f};
    return s;
}

// ─────────────────────────────────────────────────────────────────────────────
// vc12 — Virginia Count 12  (12 rounds, par time)
//
// 6 paper targets at 7-12 m, 2 hits each. 2 boxes, 1 wall.
// Par time 15 s.
// ─────────────────────────────────────────────────────────────────────────────

StageDef StageLibrary::MakeVC12() const {
    ResetIdCounter();
    StageDef s;
    s.id        = "vc12";
    s.name      = "Virginia Count 12";
    s.type      = StageType::VirginiaCount;
    s.minRounds = 12;
    s.maxPoints = 60;  // 6 paper × 2 hits × 5 pts
    s.parTime   = 15.0f;

    // 6 paper targets in a staggered arrangement
    s.targets.push_back(PaperTarget({-3.0f, 1.5f,  7.0f}));
    s.targets.push_back(PaperTarget({-1.5f, 1.5f,  9.0f}));
    s.targets.push_back(PaperTarget({ 0.0f, 1.5f, 12.0f}));
    s.targets.push_back(PaperTarget({ 1.5f, 1.5f, 10.0f}));
    s.targets.push_back(PaperTarget({ 3.0f, 1.5f,  8.0f}));
    s.targets.push_back(PaperTarget({ 4.5f, 1.5f, 11.0f}));

    // 2 shooting boxes
    s.shootingBoxes.push_back(MakeBox({-1.5f, 0.0f, 0.0f}, 1));
    s.shootingBoxes.push_back(MakeBox({ 1.5f, 0.0f, 0.0f}, 2));

    // Center barricade
    s.walls.push_back(MakeWall({0.0f, 1.0f, 4.0f}, {1.2f, 2.4f, 0.1f}));

    s.startPosition = {-1.5f, 0.0f, -1.0f};
    return s;
}

// ─────────────────────────────────────────────────────────────────────────────
// vc18 — Virginia Count 18  (18 rounds, par time)
//
// 6 paper targets (12 hits) + 3 steel poppers + 3 steel plates = 18 rounds.
// 3 shooting boxes, 2 walls. Par time 25 s.
// ─────────────────────────────────────────────────────────────────────────────

StageDef StageLibrary::MakeVC18() const {
    ResetIdCounter();
    StageDef s;
    s.id        = "vc18";
    s.name      = "Virginia Count 18";
    s.type      = StageType::VirginiaCount;
    s.minRounds = 18;
    s.maxPoints = 90;  // 6 paper × 10 + 3 poppers × 5 + 3 plates × 5
    s.parTime   = 25.0f;

    // Paper targets at 10-20 m
    s.targets.push_back(PaperTarget({-4.0f, 1.5f, 10.0f}));
    s.targets.push_back(PaperTarget({-2.0f, 1.5f, 14.0f}, true));
    s.targets.push_back(PaperTarget({ 0.0f, 1.5f, 12.0f}));
    s.targets.push_back(PaperTarget({ 2.0f, 1.5f, 18.0f}));
    s.targets.push_back(PaperTarget({ 4.0f, 1.5f, 15.0f}, true));
    s.targets.push_back(PaperTarget({ 6.0f, 1.5f, 20.0f}));

    // Steel poppers
    s.targets.push_back(SteelPopper({-3.0f, 0.6f, 11.0f}));
    s.targets.push_back(SteelPopper({ 1.0f, 0.6f, 13.0f}));
    s.targets.push_back(SteelPopper({ 5.0f, 0.6f, 16.0f}));

    // Steel plates at further distances
    s.targets.push_back(SteelPlate({-1.0f, 1.3f, 17.0f}, 0.15f));
    s.targets.push_back(SteelPlate({ 3.0f, 1.3f, 19.0f}, 0.15f));
    s.targets.push_back(SteelPlate({ 7.0f, 1.3f, 21.0f}, 0.12f));

    // 3 shooting boxes
    s.shootingBoxes.push_back(MakeBox({-3.0f, 0.0f, 0.0f}, 1));
    s.shootingBoxes.push_back(MakeBox({ 1.0f, 0.0f, 0.0f}, 2));
    s.shootingBoxes.push_back(MakeBox({ 5.0f, 0.0f, 0.0f}, 3));

    // 2 barricade walls
    s.walls.push_back(MakeWall({-1.0f, 1.0f, 4.0f}, {1.2f, 2.4f, 0.1f}));
    s.walls.push_back(MakeWall({ 3.0f, 1.0f, 5.0f}, {1.2f, 2.4f, 0.1f}));

    s.startPosition = {1.0f, 0.0f, -1.0f};
    return s;
}
