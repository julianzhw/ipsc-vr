// ─────────────────────────────────────────────────────────────────────────────
// GameManager.cpp — Stage flow, state machine, beeper, game lifecycle
// ─────────────────────────────────────────────────────────────────────────────

#include "GameManager.h"
#include "../audio/AudioSystem.h"

namespace ipsc {

// ─── Initialize ─────────────────────────────────────────────────────────────
void GameManager::Initialize() {
    m_currentState   = GameState::Menu;
    m_stageTime      = 0.f;
    m_roundsFired    = 0;
    m_stageComplete  = false;
    m_beeperFired    = false;
    m_standBySent    = false;
    m_countdownTimer = 0.f;
    m_hitRecords.clear();
    m_result = {};

    LOGI("GameManager initialized — state: Menu");
}

// ─── State transition ───────────────────────────────────────────────────────
void GameManager::SetState(GameState newState) {
    LOGI("GameManager state: %d -> %d",
         static_cast<int>(m_currentState), static_cast<int>(newState));
    m_currentState = newState;
}

// ─── Main update dispatch ───────────────────────────────────────────────────
void GameManager::Update(float deltaTime, const InputState& input) {
    switch (m_currentState) {
        case GameState::Menu:        UpdateMenu(deltaTime, input);        break;
        case GameState::StageSelect: UpdateStageSelect(deltaTime, input); break;
        case GameState::Countdown:   UpdateCountdown(deltaTime, input);   break;
        case GameState::Live:        UpdateLive(deltaTime, input);        break;
        case GameState::Review:      UpdateReview(deltaTime, input);      break;
        case GameState::Paused:      UpdatePaused(deltaTime, input);      break;
    }
}

// ─── Menu state ─────────────────────────────────────────────────────────────
void GameManager::UpdateMenu(float /*dt*/, const InputState& input) {
    // Right trigger or B button enters stage select
    if (input.Right().triggerJustClicked || input.Right().bJustPressed) {
        SetState(GameState::StageSelect);
    }
}

// ─── Stage Select state ────────────────────────────────────────────────────
void GameManager::UpdateStageSelect(float /*dt*/, const InputState& input) {
    // Stage browsing handled by UI system; confirm calls StartStage().
    // Menu button returns to main menu.
    if (input.Left().menuJustPressed) {
        SetState(GameState::Menu);
    }
}

// ─── Countdown state ───────────────────────────────────────────────────────
// IPSC procedure: RO says "Stand by", then random 1–3 s pause, then beep.
void GameManager::UpdateCountdown(float dt, const InputState& input) {
    // Abort
    if (input.Left().menuJustPressed) {
        AbortStage();
        return;
    }

    // "Stand by" voice cue — once
    if (!m_standBySent) {
        m_standBySent = true;
        if (m_onSound) m_onSound(SoundId::RangeHot);
        LOGI("Countdown: Stand by...");
    }

    m_countdownTimer -= dt;

    if (m_countdownTimer <= 0.f && !m_beeperFired) {
        // BEEP — go live
        m_beeperFired = true;
        if (m_onBeep) m_onBeep();
        if (m_onSound) m_onSound(SoundId::Beeper);
        if (m_onHaptic) m_onHaptic(Hand::Right, 1.0f, 0.15f);

        LOGI("BEEP! Stage is live.");
        m_stageTime = 0.f;
        SetState(GameState::Live);
    }
}

// ─── Live state ─────────────────────────────────────────────────────────────
void GameManager::UpdateLive(float dt, const InputState& input) {
    // Pause
    if (input.Left().menuJustPressed) {
        SetState(GameState::Paused);
        return;
    }

    // Accumulate stage time
    m_stageTime += dt;

    // Check for stage completion
    if (!m_stageComplete && CheckStageComplete()) {
        CompleteStage();
    }
}

// ─── Review state ───────────────────────────────────────────────────────────
void GameManager::UpdateReview(float /*dt*/, const InputState& input) {
    if (input.Right().triggerJustClicked || input.Right().bJustPressed) {
        SetState(GameState::Menu);
    }
}

// ─── Paused state ───────────────────────────────────────────────────────────
void GameManager::UpdatePaused(float /*dt*/, const InputState& input) {
    // Resume
    if (input.Right().bJustPressed) {
        SetState(GameState::Live);
        return;
    }
    // Abort
    if (input.Left().menuJustPressed) {
        AbortStage();
    }
}

// ─── Start a stage ──────────────────────────────────────────────────────────
void GameManager::StartStage(const StageDef& stage) {
    m_currentStage   = stage;
    m_stageTime      = 0.f;
    m_roundsFired    = 0;
    m_stageComplete  = false;
    m_beeperFired    = false;
    m_standBySent    = false;
    m_hitRecords.clear();
    m_result = {};

    // IPSC Rule 8.3.5: Random delay between 1 and 3 seconds after "Stand by"
    std::uniform_real_distribution<float> dist(1.0f, 3.0f);
    m_countdownTimer = dist(m_rng);

    LOGI("StartStage: '%s' — countdown %.2f s",
         stage.name.c_str(), m_countdownTimer);

    SetState(GameState::Countdown);
}

// ─── Abort ──────────────────────────────────────────────────────────────────
void GameManager::AbortStage() {
    LOGI("Stage aborted.");
    if (m_onSound) m_onSound(SoundId::RangeCold);
    SetState(GameState::Menu);
}

// ─── Record a hit on a target ───────────────────────────────────────────────
void GameManager::RecordHit(int targetId, HitZone zone, glm::vec3 hitPoint) {
    if (m_currentState != GameState::Live) return;

    HitRecord rec;
    rec.targetId = targetId;
    rec.zone     = zone;
    rec.time     = m_stageTime;
    rec.hitPoint = hitPoint;
    m_hitRecords.push_back(rec);

    // Determine target type for sound selection
    bool isSteel = false;
    for (auto& tgt : m_currentStage.targets) {
        if (tgt.id == targetId) {
            isSteel = (tgt.type == TargetType::SteelPopper ||
                       tgt.type == TargetType::SteelPlate);
            break;
        }
    }

    if (isSteel) {
        if (m_onSound) m_onSound(SoundId::SteelHit);
    } else if (zone == HitZone::NoShoot) {
        if (m_onSound) m_onSound(SoundId::PaperHit);
        if (m_onHaptic) m_onHaptic(Hand::Right, 0.8f, 0.1f);
    } else {
        if (m_onSound) m_onSound(SoundId::PaperHit);
    }

    LOGI("Hit: target=%d zone=%d time=%.3f",
         targetId, static_cast<int>(zone), m_stageTime);
}

// ─── Record a shot fired (even if it missed everything) ─────────────────────
void GameManager::RecordShot() {
    if (m_currentState != GameState::Live) return;

    m_roundsFired++;

    // Virginia Count: check if round limit exhausted
    if (m_currentStage.type == StageType::VirginiaCount &&
        m_currentStage.minRounds > 0 &&
        m_roundsFired >= m_currentStage.minRounds) {
        LOGI("Virginia Count: all %d rounds expended.", m_roundsFired);
        if (!m_stageComplete) {
            CompleteStage();
        }
    }
}

// ─── Check if all required targets have been engaged ────────────────────────
bool GameManager::CheckStageComplete() const {
    for (auto& tgt : m_currentStage.targets) {
        if (!tgt.isRequired) continue;

        if (tgt.type == TargetType::PaperIPSC || tgt.type == TargetType::Mover) {
            int hitsOnTarget = 0;
            for (auto& h : m_hitRecords) {
                if (h.targetId == tgt.id && h.zone != HitZone::NoShoot) {
                    hitsOnTarget++;
                }
            }
            if (hitsOnTarget < tgt.requiredHits) return false;

        } else if (tgt.type == TargetType::SteelPopper ||
                   tgt.type == TargetType::SteelPlate) {
            bool hit = false;
            for (auto& h : m_hitRecords) {
                if (h.targetId == tgt.id) { hit = true; break; }
            }
            if (!hit) return false;
        }
    }

    return true;
}

// ─── Completion query ───────────────────────────────────────────────────────
bool GameManager::IsStageComplete() const {
    return m_stageComplete;
}

// ─── Complete the stage — transition to Review ──────────────────────────────
void GameManager::CompleteStage() {
    m_stageComplete = true;

    if (m_onBeep) m_onBeep();
    if (m_onSound) m_onSound(SoundId::ParTime);
    if (m_onHaptic) m_onHaptic(Hand::Right, 0.6f, 0.2f);

    m_result = m_scorer.Calculate(m_currentStage, m_hitRecords, m_stageTime);

    LOGI("Stage complete! Time=%.3f  Points=%d  HF=%.4f  Class=%s",
         m_result.finalTime,
         m_result.totalPoints,
         m_result.hitFactor,
         m_result.classification.c_str());
    LOGI("  A=%d  C=%d  D=%d  M=%d  NS=%d  Steel=%d/%d  FTN=%d",
         m_result.alphas, m_result.charlies, m_result.deltas,
         m_result.misses, m_result.noshoots,
         m_result.steelHits, m_result.steelHits + m_result.steelMisses,
         m_result.ftnPenalties);

    SetState(GameState::Review);
}

} // namespace ipsc
