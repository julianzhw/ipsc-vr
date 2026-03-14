#pragma once
// ─────────────────────────────────────────────────────────────────────────────
// IPSCScoring.h — Full IPSC Rulebook 2023 scoring engine
// ─────────────────────────────────────────────────────────────────────────────

#include "../core/Types.h"
#include "../stages/StageDefinition.h"

#include <string>
#include <vector>

namespace ipsc {

// ─── Hit record — one bullet impact ─────────────────────────────────────────
struct HitRecord {
    int       targetId  = -1;
    HitZone   zone      = HitZone::Miss;
    float     time      = 0.f;
    glm::vec3 hitPoint  = glm::vec3(0.f);
};

// ─── Stage result — final score breakdown ───────────────────────────────────
struct StageResult {
    float       finalTime       = 0.f;
    float       hitFactor       = 0.f;
    int         totalPoints     = 0;
    int         alphas          = 0;
    int         charlies        = 0;
    int         deltas          = 0;
    int         misses          = 0;
    int         noshoots        = 0;
    int         steelHits       = 0;
    int         steelMisses     = 0;
    int         penalties       = 0;
    int         penaltyPoints   = 0;
    int         ftnPenalties    = 0;
    std::string classification;
};

// ─────────────────────────────────────────────────────────────────────────────
class IPSCScoring {
public:
    // Per IPSC Rulebook 2023
    static constexpr int ALPHA_POINTS       =  5;
    static constexpr int CHARLIE_POINTS     =  3;
    static constexpr int DELTA_POINTS       =  1;
    static constexpr int STEEL_HIT_POINTS   =  5;
    static constexpr int MISS_PENALTY       = 10;   // Rule 9.5
    static constexpr int NOSHOOT_PENALTY    = 10;   // Rule 9.1.3
    static constexpr int PROCEDURAL_PENALTY = 10;   // Rule 10.2.5 (Comstock)
    static constexpr int FTN_PENALTY        = 10;   // Rule 9.7

    static constexpr int REQUIRED_HITS_PER_PAPER = 2;

    StageResult Calculate(const StageDef& stage,
                          const std::vector<HitRecord>& hits,
                          float time) const;

    int         PointsForZone(HitZone zone) const;
    float       CalculateHitFactor(int totalPoints, float time) const;
    std::string Classify(float hitFactor, float stageHHF) const;

    int CountAlphas(const std::vector<HitRecord>& hits) const;
    int CountCharlies(const std::vector<HitRecord>& hits) const;
    int CountDeltas(const std::vector<HitRecord>& hits) const;
    int CountMisses(const std::vector<HitRecord>& hits) const;
    int CountNoShoots(const std::vector<HitRecord>& hits) const;
    int CountSteelHits(const std::vector<HitRecord>& hits) const;

private:
    std::vector<HitRecord> BestHitsForTarget(
        const std::vector<HitRecord>& allHits,
        int targetId,
        int maxHits) const;
};

} // namespace ipsc
