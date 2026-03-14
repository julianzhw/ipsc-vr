#pragma once

#include <SLES/OpenSLES.h>
#include <SLES/OpenSLES_Android.h>
#include <android/asset_manager.h>
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include <cstdint>
#include <map>
#include <string>

namespace ipsc {

// ─────────────────────────────────────────────────────────────────────────────
// Sound identifiers
// ─────────────────────────────────────────────────────────────────────────────
enum class SoundId {
    Gunshot,
    DryFire,
    BrassEject,
    MagOut,
    MagIn,
    SlideRelease,
    SteelHit,
    SteelFall,
    PaperHit,
    Beeper,
    ParTime,
    RangeHot,
    RangeCold,
    Count
};

// ─────────────────────────────────────────────────────────────────────────────
// Raw PCM buffer
// ─────────────────────────────────────────────────────────────────────────────
struct SoundBuffer {
    int16_t* data        = nullptr;
    int32_t  sampleCount = 0;
    int32_t  sampleRate  = 0;
    int32_t  channels    = 0;
};

// ─────────────────────────────────────────────────────────────────────────────
// Spatial audio system backed by OpenSL ES
// ─────────────────────────────────────────────────────────────────────────────
class AudioSystem {
public:
    static constexpr int MAX_VOICES = 8;

    AudioSystem()  = default;
    ~AudioSystem() = default;

    AudioSystem(const AudioSystem&)            = delete;
    AudioSystem& operator=(const AudioSystem&) = delete;

    bool Initialize(AAssetManager* assetManager);
    void Shutdown();

    bool LoadSound(SoundId id, const std::string& assetPath, AAssetManager* mgr);
    void LoadAllSounds(AAssetManager* mgr);

    void Play(SoundId id);
    void Play3D(SoundId id,
                const glm::vec3& position,
                const glm::vec3& listenerPos,
                const glm::vec3& listenerFwd);

    void SetListenerPose(const glm::vec3& position, const glm::quat& orientation);
    void StopAll();

private:
    struct Voice {
        SLObjectItf      playerObject     = nullptr;
        SLPlayItf        playerPlay       = nullptr;
        SLBufferQueueItf playerBufferQueue = nullptr;
        SLVolumeItf      playerVolume     = nullptr;
        bool             active           = false;
        uint64_t         startOrder       = 0;
        SoundId          currentSound     = SoundId::Count;
    };

    bool CreateVoice(Voice& voice);
    void DestroyVoice(Voice& voice);
    int  AcquireVoice();
    void ApplySpatial(Voice& voice, const glm::vec3& srcPos,
                      const glm::vec3& listenerPos,
                      const glm::vec3& listenerFwd);

    // OpenSL ES core objects
    SLObjectItf  m_engineObject   = nullptr;
    SLEngineItf  m_engineEngine   = nullptr;
    SLObjectItf  m_outputMixObject = nullptr;

    // Voice pool
    Voice    m_voices[MAX_VOICES] = {};
    uint64_t m_voiceCounter       = 0;

    // Loaded sounds
    std::map<SoundId, SoundBuffer> m_soundBuffers;

    // Listener state
    glm::vec3  m_listenerPos = glm::vec3(0.0f);
    glm::quat  m_listenerOri = glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
};

} // namespace ipsc
