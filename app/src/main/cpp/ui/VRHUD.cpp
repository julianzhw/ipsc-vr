// ─────────────────────────────────────────────────────────────────────────────
// VRHUD.cpp — World-space HUD for IPSC VR (Quest 3)
// ─────────────────────────────────────────────────────────────────────────────
#include "ui/VRHUD.h"

#include <cmath>
#include <sstream>
#include <iomanip>

namespace ipsc {

// ─── Segment patterns for digits 0-9 ───────────────────────────────────────────
// Segments:  0=top, 1=top-left, 2=top-right, 3=middle, 4=bottom-left, 5=bottom-right, 6=bottom
const bool kDigitPatterns[10][7] = {
    {1, 1, 1, 0, 1, 1, 1},  // 0
    {0, 0, 1, 0, 0, 1, 0},  // 1
    {1, 0, 1, 1, 1, 0, 1},  // 2
    {1, 0, 1, 1, 0, 1, 1},  // 3
    {1, 1, 1, 1, 0, 1, 0},  // 4
    {1, 1, 0, 1, 0, 1, 1},  // 5
    {1, 1, 0, 1, 1, 1, 1},  // 6
    {1, 0, 1, 0, 0, 1, 0},  // 7
    {1, 1, 1, 1, 1, 1, 1},  // 8
    {1, 1, 1, 1, 0, 1, 1},  // 9
};

// ─── Lifecycle ─────────────────────────────────────────────────────────────────

void VRHUD::Initialize(Renderer* renderer) {
    renderer_ = renderer;
    LOGI("VRHUD::Initialize");

    titlePanel_.position = glm::vec3(0.0f, 0.3f, -1.5f);
    titlePanel_.visible = false;

    promptPanel_.position = glm::vec3(0.0f, -0.1f, -1.5f);
    promptPanel_.visible = false;

    timerPanel_.position = glm::vec3(0.0f, 0.4f, -1.5f);
    timerPanel_.visible = false;

    ammoPanel_.position = glm::vec3(0.3f, -0.1f, -1.5f);
    ammoPanel_.visible = false;

    magPanel_.position = glm::vec3(0.3f, -0.25f, -1.5f);
    magPanel_.visible = false;

    scorePanel_.position = glm::vec3(0.0f, 0.0f, -1.5f);
    scorePanel_.visible = false;

    countdownPanel_.position = glm::vec3(0.0f, 0.0f, -1.5f);
    countdownPanel_.visible = false;

    LOGI("VRHUD initialized");
}

// ─── Per-frame update ─────────────────────────────────────────────────────────

void VRHUD::Update(float dt, GameState state, float stageTime,
                   int ammo, int magsLeft, const StageResult& result) {
    currentState_ = state;
    stageTime_ = stageTime;
    ammo_ = ammo;
    magsLeft_ = magsLeft;
    result_ = result;

    titlePanel_.visible = (state == GameState::Menu);
    promptPanel_.visible = (state == GameState::Menu);
    timerPanel_.visible = (state == GameState::Live || state == GameState::Review);
    ammoPanel_.visible = (state == GameState::Live);
    magPanel_.visible = (state == GameState::Live);
    scorePanel_.visible = (state == GameState::Review);
    countdownPanel_.visible = (state == GameState::Countdown);
}

// ─── Attach HUD to player head pose ─────────────────────────────────────────

void VRHUD::SetPlayerPose(const glm::vec3& headPos, const glm::quat& headOri) {
    glm::vec3 forward = headOri * glm::vec3(0.0f, 0.0f, -1.0f);
    glm::vec3 right = headOri * glm::vec3(1.0f, 0.0f, 0.0f);
    glm::vec3 up = headOri * glm::vec3(0.0f, 1.0f, 0.0f);

    glm::vec3 hudPos = headPos + forward * kHUDDistance + up * kHUDDropY;

    hudAnchorPos_ = hudPos;
    hudAnchorOri_ = headOri;
}

// ─── Collect renderable objects ─────────────────────────────────────────────

std::vector<RenderObject> VRHUD::GetRenderObjects() const {
    std::vector<RenderObject> objects;

    switch (currentState_) {
        case GameState::Menu:
            objects = BuildMenuObjects();
            break;
        case GameState::StageSelect:
            break;
        case GameState::Countdown:
            objects = BuildCountdownObjects();
            break;
        case GameState::Live:
            objects = BuildLiveObjects();
            break;
        case GameState::Review:
            objects = BuildReviewObjects();
            break;
        case GameState::Paused:
            break;
    }

    for (auto& obj : objects) {
        glm::vec3 offset = hudAnchorPos_;
        obj.transform.position = obj.transform.position + offset;
    }

    return objects;
}

// ─── Seven-segment digit pattern ─────────────────────────────────────────────

SevenSegmentDigit VRHUD::DigitPattern(int digit) {
    SevenSegmentDigit d;
    if (digit >= 0 && digit <= 9) {
        for (int i = 0; i < 7; ++i) {
            d.segments[i] = kDigitPatterns[digit][i];
        }
    }
    return d;
}

// ─── Build digit quads ────────────────────────────────────────────────────────

std::vector<RenderObject> VRHUD::BuildDigitQuads(
    int digit, const glm::vec3& origin, float digitHeight,
    const Color& color) const {

    std::vector<RenderObject> objects;
    SevenSegmentDigit d = DigitPattern(digit);

    float thickness = digitHeight * 0.15f;
    float gap = digitHeight * 0.05f;
    float width = digitHeight * 0.6f;

    glm::vec3 segPos;
    glm::vec3 segSize;

    for (int i = 0; i < 7; ++i) {
        if (!d.segments[i]) continue;

        RenderObject obj;
        obj.mesh = renderer_->quadMesh;
        obj.material.albedo = glm::vec4(color.r, color.g, color.b, 1.0f);
        obj.material.metallic = 0.0f;
        obj.material.roughness = 1.0f;
        obj.visible = true;

        switch (i) {
            case 0: // top horizontal
                segPos = origin + glm::vec3(width * 0.5f, digitHeight - thickness * 0.5f, 0.0f);
                segSize = glm::vec3(width, thickness, 0.001f);
                break;
            case 1: // top-left vertical
                segPos = origin + glm::vec3(thickness * 0.5f, digitHeight * 0.5f + gap * 0.5f, 0.0f);
                segSize = glm::vec3(thickness, digitHeight * 0.5f - gap, 0.001f);
                break;
            case 2: // top-right vertical
                segPos = origin + glm::vec3(width - thickness * 0.5f, digitHeight * 0.5f + gap * 0.5f, 0.0f);
                segSize = glm::vec3(thickness, digitHeight * 0.5f - gap, 0.001f);
                break;
            case 3: // middle horizontal
                segPos = origin + glm::vec3(width * 0.5f, digitHeight * 0.5f, 0.0f);
                segSize = glm::vec3(width, thickness, 0.001f);
                break;
            case 4: // bottom-left vertical
                segPos = origin + glm::vec3(thickness * 0.5f, gap * 0.5f + thickness * 0.5f, 0.0f);
                segSize = glm::vec3(thickness, digitHeight * 0.5f - gap, 0.001f);
                break;
            case 5: // bottom-right vertical
                segPos = origin + glm::vec3(width - thickness * 0.5f, gap * 0.5f + thickness * 0.5f, 0.0f);
                segSize = glm::vec3(thickness, digitHeight * 0.5f - gap, 0.001f);
                break;
            case 6: // bottom horizontal
                segPos = origin + glm::vec3(width * 0.5f, thickness * 0.5f, 0.0f);
                segSize = glm::vec3(width, thickness, 0.001f);
                break;
        }

        obj.transform.position = segPos;
        obj.transform.scale = segSize;
        objects.push_back(obj);
    }

    return objects;
}

// ─── Build number quads ───────────────────────────────────────────────────────

std::vector<RenderObject> VRHUD::BuildNumberQuads(
    float number, int intDigits, int fracDigits,
    const glm::vec3& origin, float digitHeight,
    const Color& color) const {

    std::vector<RenderObject> objects;

    float digitWidth = digitHeight * 0.6f;
    float spacing = digitHeight * 0.1f;
    float totalWidth = intDigits * (digitWidth + spacing);

    if (fracDigits > 0) {
        totalWidth += spacing;
        totalWidth += fracDigits * (digitWidth + spacing);
    }

    glm::vec3 cursor = origin;
    cursor.x -= totalWidth * 0.5f;

    int intPart = static_cast<int>(number);
    for (int i = intDigits - 1; i >= 0; --i) {
        int digit = intPart % 10;
        auto digitObjs = BuildDigitQuads(digit, cursor, digitHeight, color);
        objects.insert(objects.end(), digitObjs.begin(), digitObjs.end());
        cursor.x += digitWidth + spacing;
        intPart /= 10;
    }

    if (fracDigits > 0) {
        // Decimal point
        const float thickness = 0.002f;
        RenderObject dot;
        dot.mesh = renderer_->quadMesh;
        dot.transform.position = cursor;
        dot.transform.scale = glm::vec3(thickness * 2.0f, thickness * 2.0f, 0.001f);
        dot.material.albedo = glm::vec4(color.r, color.g, color.b, 1.0f);
        dot.material.metallic = 0.0f;
        dot.material.roughness = 1.0f;
        dot.visible = true;
        objects.push_back(dot);

        cursor.x += spacing;

        float frac = number - static_cast<int>(number);
        for (int i = 0; i < fracDigits; ++i) {
            frac *= 10;
            int digit = static_cast<int>(frac) % 10;
            auto digitObjs = BuildDigitQuads(digit, cursor, digitHeight, color);
            objects.insert(objects.end(), digitObjs.begin(), digitObjs.end());
            cursor.x += digitWidth + spacing;
        }
    }

    return objects;
}

// ─── Menu ───────────────────────────────────────────────────────────────────

std::vector<RenderObject> VRHUD::BuildMenuObjects() const {
    std::vector<RenderObject> objects;

    Color titleColor = {1.0f, 0.8f, 0.0f, 1.0f};
    float titleHeight = 0.08f;

    std::string title = "IPSC VR";
    for (size_t i = 0; i < title.length(); ++i) {
        RenderObject obj;
        obj.mesh = renderer_->quadMesh;
        obj.transform.position = titlePanel_.position + glm::vec3((float)i * titleHeight * 0.8f - title.length() * titleHeight * 0.4f, 0.0f, 0.0f);
        obj.transform.scale = glm::vec3(titleHeight * 0.7f, titleHeight, 0.001f);
        obj.material.albedo = glm::vec4(titleColor.r, titleColor.g, titleColor.b, 1.0f);
        obj.material.metallic = 0.0f;
        obj.material.roughness = 1.0f;
        obj.visible = true;
        objects.push_back(obj);
    }

    Color promptColor = {0.7f, 0.7f, 0.7f, 1.0f};
    float promptHeight = 0.04f;

    std::string prompt = "Press B to start";
    for (size_t i = 0; i < prompt.length(); ++i) {
        RenderObject obj;
        obj.mesh = renderer_->quadMesh;
        obj.transform.position = promptPanel_.position + glm::vec3((float)i * promptHeight * 0.6f - prompt.length() * promptHeight * 0.3f, 0.0f, 0.0f);
        obj.transform.scale = glm::vec3(promptHeight * 0.5f, promptHeight, 0.001f);
        obj.material.albedo = glm::vec4(promptColor.r, promptColor.g, promptColor.b, 1.0f);
        obj.material.metallic = 0.0f;
        obj.material.roughness = 1.0f;
        obj.visible = true;
        objects.push_back(obj);
    }

    return objects;
}

// ─── Countdown ────────────────────────────────────────────────────────────────

std::vector<RenderObject> VRHUD::BuildCountdownObjects() const {
    std::vector<RenderObject> objects;

    int countdown = static_cast<int>(ceil(stageTime_));
    countdown = std::max(0, countdown);

    Color timerColor = {1.0f, 0.2f, 0.2f, 1.0f};
    float digitHeight = 0.15f;

    if (countdown < 10) {
        auto digitObjs = BuildDigitQuads(countdown, countdownPanel_.position, digitHeight, timerColor);
        objects.insert(objects.end(), digitObjs.begin(), digitObjs.end());
    } else {
        int tens = countdown / 10;
        int ones = countdown % 10;
        glm::vec3 pos = countdownPanel_.position;
        pos.x -= digitHeight * 0.6f * 0.5f;
        auto tensObjs = BuildDigitQuads(tens, pos, digitHeight, timerColor);
        objects.insert(objects.end(), tensObjs.begin(), tensObjs.end());
        pos.x += digitHeight * 0.6f + digitHeight * 0.1f;
        auto onesObjs = BuildDigitQuads(ones, pos, digitHeight, timerColor);
        objects.insert(objects.end(), onesObjs.begin(), onesObjs.end());
    }

    return objects;
}

// ─── Live (shooting) ─────────────────────────────────────────────────────────

std::vector<RenderObject> VRHUD::BuildLiveObjects() const {
    std::vector<RenderObject> objects;

    Color timerColor = {1.0f, 1.0f, 1.0f, 1.0f};
    if (stageTime_ > 0.0f && stageTime_ < 3.0f) {
        timerColor = {1.0f, 0.2f, 0.2f, 1.0f};
    }

    float timerHeight = 0.08f;
    auto timerObjs = BuildNumberQuads(stageTime_, 2, 2, timerPanel_.position, timerHeight, timerColor);
    objects.insert(objects.end(), timerObjs.begin(), timerObjs.end());

    Color ammoColor = {0.2f, 1.0f, 0.2f, 1.0f};
    float ammoHeight = 0.05f;
    auto ammoObjs = BuildNumberQuads((float)ammo_, 2, 0, ammoPanel_.position, ammoHeight, ammoColor);
    objects.insert(objects.end(), ammoObjs.begin(), ammoObjs.end());

    Color magColor = {0.8f, 0.8f, 0.8f, 1.0f};
    auto magObjs = BuildNumberQuads((float)magsLeft_, 1, 0, magPanel_.position, ammoHeight * 0.8f, magColor);
    objects.insert(objects.end(), magObjs.begin(), magObjs.end());

    return objects;
}

// ─── Review (post-stage) ─────────────────────────────────────────────────────

std::vector<RenderObject> VRHUD::BuildReviewObjects() const {
    std::vector<RenderObject> objects;

    Color timerColor = {1.0f, 1.0f, 1.0f, 1.0f};
    float timerHeight = 0.06f;

    auto timerObjs = BuildNumberQuads(result_.finalTime, 2, 2, timerPanel_.position, timerHeight, timerColor);
    objects.insert(objects.end(), timerObjs.begin(), timerObjs.end());

    Color scoreColor = {1.0f, 0.8f, 0.0f, 1.0f};
    float scoreHeight = 0.05f;
    glm::vec3 scorePos = scorePanel_.position + glm::vec3(0.0f, -0.1f, 0.0f);
    auto scoreObjs = BuildNumberQuads(result_.hitFactor, 1, 2, scorePos, scoreHeight, scoreColor);
    objects.insert(objects.end(), scoreObjs.begin(), scoreObjs.end());

    std::string hitCounts = "A:" + std::to_string(result_.alphas) +
                           " C:" + std::to_string(result_.charlies) +
                           " D:" + std::to_string(result_.deltas) +
                           " M:" + std::to_string(result_.misses);

    Color hitsColor = {0.7f, 0.7f, 0.7f, 1.0f};
    float hitsHeight = 0.03f;
    glm::vec3 hitsPos = scorePanel_.position + glm::vec3(-0.05f, -0.18f, 0.0f);

    for (size_t i = 0; i < hitCounts.length() && i < 20; ++i) {
        RenderObject obj;
        obj.mesh = renderer_->quadMesh;
        obj.transform.position = hitsPos + glm::vec3((float)i * hitsHeight * 0.5f, 0.0f, 0.0f);
        obj.transform.scale = glm::vec3(hitsHeight * 0.4f, hitsHeight, 0.001f);
        obj.material.albedo = glm::vec4(hitsColor.r, hitsColor.g, hitsColor.b, 1.0f);
        obj.material.metallic = 0.0f;
        obj.material.roughness = 1.0f;
        obj.visible = true;
        objects.push_back(obj);
    }

    return objects;
}

// ─── Utility ─────────────────────────────────────────────────────────────────

RenderObject VRHUD::MakeQuad(const glm::vec3& pos, const glm::vec3& size,
                            const Color& color) const {
    RenderObject obj;
    obj.mesh = const_cast<Renderer*>(renderer_)->quadMesh;
    obj.transform.position = pos;
    obj.transform.scale = size;
    obj.material.albedo = glm::vec4(color.r, color.g, color.b, 1.0f);
    obj.material.metallic = 0.0f;
    obj.material.roughness = 1.0f;
    obj.visible = true;
    return obj;
}

std::vector<RenderObject> VRHUD::BuildTextQuads(
    const std::string& text, const glm::vec3& origin,
    float charHeight, const Color& color) const {

    std::vector<RenderObject> objects;

    float charWidth = charHeight * 0.6f;
    float spacing = charHeight * 0.1f;

    glm::vec3 cursor = origin;

    for (char c : text) {
        if (c >= 'A' && c <= 'Z') {
            RenderObject obj;
            obj.mesh = renderer_->quadMesh;
            obj.transform.position = cursor;
            obj.transform.scale = glm::vec3(charWidth, charHeight, 0.001f);
            obj.material.albedo = glm::vec4(color.r, color.g, color.b, 1.0f);
            obj.material.metallic = 0.0f;
            obj.material.roughness = 1.0f;
            obj.visible = true;
            objects.push_back(obj);
        } else if (c >= '0' && c <= '9') {
            auto digitObjs = BuildDigitQuads(c - '0', cursor, charHeight, color);
            objects.insert(objects.end(), digitObjs.begin(), digitObjs.end());
        }

        cursor.x += charWidth + spacing;
    }

    return objects;
}

} // namespace ipsc
