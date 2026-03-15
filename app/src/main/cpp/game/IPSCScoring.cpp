// ─────────────────────────────────────────────────────────────────────────────
// IPSCScoring.cpp — Full IPSC Rulebook 2023 scoring engine
// ─────────────────────────────────────────────────────────────────────────────

#include "IPSCScoring.h"
#include <algorithm>

namespace ipsc {

// ─── Points for a hit zone ──────────────────────────────────────────────────
int IPSCScoring::PointsForZone(HitZone zone) const {
    switch (zone) {
        case HitZone::Alpha:   return ALPHA_POINTS;
        case HitZone::Charlie: return CHARLIE_POINTS;
        case HitZone::Delta:   return DELTA_POINTS;
        case HitZone::Miss:    return 0;
        case HitZone::NoShoot: return 0;
    }
    return 0;
}

// ─── Hit factor (Comstock) ──────────────────────────────────────────────────
float IPSCScoring::CalculateHitFactor(int totalPoints, float time) const {
    if (time <= 0.f) return 0.f;
    return static_cast<float>(totalPoints) / time;
}

// ─── Classification based on percentage of stage HHF ────────────────────────
// Per IPSC Appendix D4:
//   GM ≥ 95%, M ≥ 85%, A ≥ 75%, B ≥ 60%, C ≥ 40%, D < 40%
std::string IPSCScoring::Classify(float hitFactor, float stageHHF) const {
    if (stageHHF <= 0.f) return "Unclassified";

    float pct = (hitFactor / stageHHF) * 100.f;

    if (pct >= 95.f) return "Grand Master";
    if (pct >= 85.f) return "Master";
    if (pct >= 75.f) return "A";
    if (pct >= 60.f) return "B";
    if (pct >= 40.f) return "C";
    return "D";
}

// ─── Select best N hits for a paper target ──────────────────────────────────
// IPSC Rule 9.4.1: Only the best 2 hits on each paper target count.
// Best = highest point value; ties broken by earliest time.
std::vector<HitRecord> IPSCScoring::BestHitsForTarget(
        const std::vector<HitRecord>& allHits,
        int targetId,
        int maxHits) const {

    std::vector<HitRecord> targetHits;
    for (auto& h : allHits) {
        if (h.targetId == targetId && h.zone != HitZone::NoShoot) {
            targetHits.push_back(h);
        }
    }

    std::sort(targetHits.begin(), targetHits.end(),
        [this](const HitRecord& a, const HitRecord& b) {
            int pa = PointsForZone(a.zone);
            int pb = PointsForZone(b.zone);
            if (pa != pb) return pa > pb;
            return a.time < b.time;
        });

    if (static_cast<int>(targetHits.size()) > maxHits) {
        targetHits.resize(maxHits);
    }
    return targetHits;
}

// ─── Main scoring calculation ───────────────────────────────────────────────
StageResult IPSCScoring::Calculate(
        const StageDef& stage,
        const std::vector<HitRecord>& hits,
        float time) const {

    StageResult result;
    result.finalTime = time;

    int scoringPoints = 0;

    // ── 1. Score paper targets (best 2 hits each) ───────────────────────────
    for (auto& tgt : stage.targets) {
        bool isPaper = (tgt.type == TargetType::PaperIPSC ||
                        tgt.type == TargetType::Mover);
        if (!isPaper || !tgt.isRequired)
            continue;

        auto best = BestHitsForTarget(hits, tgt.id, tgt.requiredHits);
        int hitsOnTarget = static_cast<int>(best.size());

        for (auto& h : best) {
            int pts = PointsForZone(h.zone);
            scoringPoints += pts;

            switch (h.zone) {
                case HitZone::Alpha:   result.alphas++;   break;
                case HitZone::Charlie: result.charlies++; break;
                case HitZone::Delta:   result.deltas++;   break;
                default: break;
            }
        }

        // Missing required hits = miss penalty (Rule 9.5)
        int missingHits = tgt.requiredHits - hitsOnTarget;
        if (missingHits > 0) {
            result.misses += missingHits;
            scoringPoints -= missingHits * MISS_PENALTY;
        }

        // Failure to Neutralize (Rule 9.7):
        // Target was hit but no hit scored ≥ C-zone (3 pts) — additional penalty
        if (hitsOnTarget > 0) {
            bool neutralized = false;
            for (auto& h : best) {
                if (PointsForZone(h.zone) >= CHARLIE_POINTS) {
                    neutralized = true;
                    break;
                }
            }
            if (!neutralized) {
                result.ftnPenalties++;
                scoringPoints -= FTN_PENALTY;
            }
        }
    }

    // ── 2. Score steel targets (hit/miss, 5 pts per knockdown) ──────────────
    for (auto& tgt : stage.targets) {
        bool isSteel = (tgt.type == TargetType::SteelPopper ||
                        tgt.type == TargetType::SteelPlate);
        if (!isSteel || !tgt.isRequired) continue;

        bool wasHit = false;
        for (auto& h : hits) {
            if (h.targetId == tgt.id && h.zone != HitZone::NoShoot) {
                wasHit = true;
                break;
            }
        }

        if (wasHit) {
            scoringPoints += STEEL_HIT_POINTS;
            result.steelHits++;
        } else {
            scoringPoints -= MISS_PENALTY;
            result.steelMisses++;
            result.misses++;
        }
    }

    // ── 3. No-Shoot penalties (Rule 9.1.3): −10 per hit ────────────────────
    for (auto& h : hits) {
        if (h.zone == HitZone::NoShoot) {
            result.noshoots++;
            scoringPoints -= NOSHOOT_PENALTY;
        }
    }
    // Also count hits that landed on targets typed as NoShoot
    for (auto& tgt : stage.targets) {
        if (tgt.type == TargetType::NoShoot) {
            for (auto& h : hits) {
                if (h.targetId == tgt.id && h.zone != HitZone::NoShoot) {
                    result.noshoots++;
                    scoringPoints -= NOSHOOT_PENALTY;
                }
            }
        }
    }

    // ── 4. Virginia Count: unused rounds = additional misses ────────────────
    if (stage.type == StageType::VirginiaCount && stage.minRounds > 0) {
        int totalRoundsFired = static_cast<int>(hits.size());
        if (totalRoundsFired < stage.minRounds) {
            int unusedRounds = stage.minRounds - totalRoundsFired;
            result.misses += unusedRounds;
            scoringPoints -= unusedRounds * MISS_PENALTY;
        }
    }

    // ── 5. Final totals ─────────────────────────────────────────────────────
    result.totalPoints   = scoringPoints;
    result.penaltyPoints = (result.misses * MISS_PENALTY)
                         + (result.noshoots * NOSHOOT_PENALTY)
                         + (result.ftnPenalties * FTN_PENALTY)
                         + (result.penalties * PROCEDURAL_PENALTY);
    result.hitFactor     = CalculateHitFactor(scoringPoints, time);

    // ── 6. Classification ───────────────────────────────────────────────────
    if (stage.highHitFactor > 0.f) {
        result.classification = Classify(result.hitFactor, stage.highHitFactor);
    } else if (stage.maxPoints > 0 && time > 0.f) {
        float syntheticHHF = static_cast<float>(stage.maxPoints) / time;
        float pct = (result.hitFactor / syntheticHHF) * 100.f;

        if (pct >= 95.f)      result.classification = "Grand Master";
        else if (pct >= 85.f) result.classification = "Master";
        else if (pct >= 75.f) result.classification = "A";
        else if (pct >= 60.f) result.classification = "B";
        else if (pct >= 40.f) result.classification = "C";
        else                  result.classification = "D";
    } else {
        result.classification = "Unclassified";
    }

    return result;
}

// ─── Counting helpers ───────────────────────────────────────────────────────

int IPSCScoring::CountAlphas(const std::vector<HitRecord>& hits) const {
    int n = 0;
    for (auto& h : hits) if (h.zone == HitZone::Alpha) ++n;
    return n;
}

int IPSCScoring::CountCharlies(const std::vector<HitRecord>& hits) const {
    int n = 0;
    for (auto& h : hits) if (h.zone == HitZone::Charlie) ++n;
    return n;
}

int IPSCScoring::CountDeltas(const std::vector<HitRecord>& hits) const {
    int n = 0;
    for (auto& h : hits) if (h.zone == HitZone::Delta) ++n;
    return n;
}

int IPSCScoring::CountMisses(const std::vector<HitRecord>& hits) const {
    int n = 0;
    for (auto& h : hits) if (h.zone == HitZone::Miss) ++n;
    return n;
}

int IPSCScoring::CountNoShoots(const std::vector<HitRecord>& hits) const {
    int n = 0;
    for (auto& h : hits) if (h.zone == HitZone::NoShoot) ++n;
    return n;
}

int IPSCScoring::CountSteelHits(const std::vector<HitRecord>& hits) const {
    // Note: without target-type info in HitRecord, this counts all non-Miss,
    // non-NoShoot hits. For accurate per-target-type counting, use the
    // steelHits field from the StageResult returned by Calculate().
    int n = 0;
    for (auto& h : hits) {
        if (h.zone != HitZone::Miss && h.zone != HitZone::NoShoot) ++n;
    }
    return n;
}

} // namespace ipsc
