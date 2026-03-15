#pragma once
// ─────────────────────────────────────────────────────────────────────────────
// GameManager.h — Stage flow, state machine, beeper, game lifecycle
// ─────────────────────────────────────────────────────────────────────────────

#include "../core/Types.h"
#include "../core/InputSystem.h"
#include "../stages/StageDefinition.h"
#include "IPSCScoring.h"

#include <vector>
#include <random>
#include <functional>

namespace ipsc {

// Forward declare — defined in AudioSystem.h
enum class SoundId;

class GameManager {
public:
    // ── Callbacks (set by owning code to trigger audio / haptics) ────────────
    using BeepCallback   = std::function<void()>;
    using SoundCallback  = std::function<void(SoundId id)>;
    using HapticCallback = std::function<void(Hand hand, float amplitude, float durationSec)>;

    void SetBeepCallback(BeepCallback cb)     { m_onBeep = std::move(cb); }
    void SetSoundCallback(SoundCallback cb)   { m_onSound = std::move(cb); }
    void SetHapticCallback(HapticCallback cb) { m_onHaptic = std::move(cb); }

    // ── Lifecycle ────────────────────────────────────────────────────────────
    void Initialize();
    void Update(float deltaTime, const InputState& input);

    // ── Stage control ────────────────────────────────────────────────────────
    void StartStage(const StageDef& stage);
    void AbortStage();

    // ── Hit / shot recording (called by physics / collision systems) ─────────
    void RecordHit(int targetId, HitZone zone, glm::vec3 hitPoint);
    void RecordShot();

    // ── Queries ──────────────────────────────────────────────────────────────
    bool               IsStageComplete() const;
    float              GetStageTime() const        { return m_stageTime; }
    GameState          GetState() const             { return m_currentState; }
    const StageResult& GetResult() const            { return m_result; }
    const StageDef&    GetCurrentStage() const       { return m_currentStage; }
    int                GetRoundsFired() const        { return m_roundsFired; }

    const std::vector<HitRecord>& GetHitRecords() const { return m_hitRecords; }

private:
    // ── State transitions ────────────────────────────────────────────────────
    void SetState(GameState newState);
    void CompleteStage();

    // ── Per-state update ─────────────────────────────────────────────────────
    void UpdateMenu(float dt, const InputState& input);
    void UpdateStageSelect(float dt, const InputState& input);
    void UpdateCountdown(float dt, const InputState& input);
    void UpdateLive(float dt, const InputState& input);
    void UpdateReview(float dt, const InputState& input);
    void UpdatePaused(float dt, const InputState& input);

    bool CheckStageComplete() const;

    // ── Members ──────────────────────────────────────────────────────────────
    GameState              m_currentState   = GameState::Menu;
    StageDef               m_currentStage;
    IPSCScoring            m_scorer;
    StageResult            m_result;

    float                  m_countdownTimer = 0.f;
    float                  m_stageTime      = 0.f;
    int                    m_roundsFired    = 0;
    bool                   m_stageComplete  = false;
    bool                   m_beeperFired    = false;
    bool                   m_standBySent    = false;

    std::vector<HitRecord> m_hitRecords;

    std::mt19937           m_rng{std::random_device{}()};

    BeepCallback           m_onBeep;
    SoundCallback          m_onSound;
    HapticCallback         m_onHaptic;
};

} // namespace ipsc
