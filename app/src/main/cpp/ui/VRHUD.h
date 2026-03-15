// ─────────────────────────────────────────────────────────────────────────────
// VRHUD.h — World-space HUD for IPSC VR (Quest 3)
// ─────────────────────────────────────────────────────────────────────────────
#pragma once

#include "../core/Types.h"
#include "../game/IPSCScoring.h"
#include "../rendering/Renderer.h"

#include <vector>
#include <string>

namespace ipsc {

// ─── HUD Panel ──────────────────────────────────────────────────────────────

struct HUDPanel {
    glm::vec3 position    = glm::vec3(0.0f);
    glm::quat rotation    = glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
    glm::vec3 scale       = glm::vec3(1.0f);
    bool      visible     = false;
};

// ─── Seven-segment digit layout ─────────────────────────────────────────────
// Each digit is composed of 7 thin quads arranged as:
//   ─ 0 ─
//  |       |
//  1       2
//  |       |
//   ─ 3 ─
//  |       |
//  4       5
//  |       |
//   ─ 6 ─

struct SevenSegmentDigit {
    bool segments[7] = {};   // on/off per segment
};

// ─── VRHUD ──────────────────────────────────────────────────────────────────

class VRHUD {
public:
    VRHUD()  = default;
    ~VRHUD() = default;

    // --- Lifecycle ---
    void Initialize(Renderer* renderer);

    // --- Per-frame update ---
    void Update(float dt, GameState state, float stageTime,
                int ammo, int magsLeft, const StageResult& result);

    // --- Attach HUD to player head pose ---
    void SetPlayerPose(const glm::vec3& headPos, const glm::quat& headOri);

    // --- Collect renderable objects for the current frame ---
    std::vector<RenderObject> GetRenderObjects() const;

private:
    // ─── HUD placement ──────────────────────────────────────────────────
    static constexpr float kHUDDistance     = 1.5f;    // meters in front
    static constexpr float kHUDDropY       = -0.20f;   // below eye level
    static constexpr float kHUDScale       = 0.001f;   // world-unit per panel-unit

    glm::vec3 hudAnchorPos_ = glm::vec3(0.0f);
    glm::quat hudAnchorOri_ = glm::quat(1.0f, 0.0f, 0.0f, 0.0f);

    // ─── State cache ────────────────────────────────────────────────────
    Renderer* renderer_ = nullptr;
    GameState   currentState_  = GameState::Menu;
    float       stageTime_     = 0.0f;
    int         ammo_          = 0;
    int         magsLeft_      = 0;
    StageResult result_        = {};

    // ─── Panels ─────────────────────────────────────────────────────────
    HUDPanel titlePanel_;
    HUDPanel promptPanel_;
    HUDPanel timerPanel_;
    HUDPanel ammoPanel_;
    HUDPanel magPanel_;
    HUDPanel scorePanel_;
    HUDPanel countdownPanel_;

    // ─── Seven-segment helpers ──────────────────────────────────────────
    static SevenSegmentDigit DigitPattern(int digit);

    std::vector<RenderObject> BuildDigitQuads(
        int digit, const glm::vec3& origin, float digitHeight,
        const Color& color) const;

    std::vector<RenderObject> BuildNumberQuads(
        float number, int intDigits, int fracDigits,
        const glm::vec3& origin, float digitHeight,
        const Color& color) const;

    // ─── Panel builders per state ───────────────────────────────────────
    std::vector<RenderObject> BuildMenuObjects() const;
    std::vector<RenderObject> BuildCountdownObjects() const;
    std::vector<RenderObject> BuildLiveObjects() const;
    std::vector<RenderObject> BuildReviewObjects() const;

    // ─── Utility ────────────────────────────────────────────────────────
    RenderObject MakeQuad(const glm::vec3& pos, const glm::vec3& size,
                          const Color& color) const;

    std::vector<RenderObject> BuildTextQuads(
        const std::string& text, const glm::vec3& origin,
        float charHeight, const Color& color) const;
};

} // namespace ipsc
