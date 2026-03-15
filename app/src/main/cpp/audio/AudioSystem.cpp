#include "AudioSystem.h"

#include <android/log.h>
#include <cmath>
#include <cstring>
#include <algorithm>

#define LOG_TAG "IPSC_Audio"
#define LOGI(...) __android_log_print(ANDROID_LOG_INFO,  LOG_TAG, __VA_ARGS__)
#define LOGE(...) __android_log_print(ANDROID_LOG_ERROR, LOG_TAG, __VA_ARGS__)

namespace ipsc {

// ─────────────────────────────────────────────────────────────────────────────
// WAV helpers
// ─────────────────────────────────────────────────────────────────────────────
namespace {

#pragma pack(push, 1)
struct WavRiffHeader {
    char     chunkId[4];     // "RIFF"
    uint32_t chunkSize;
    char     format[4];      // "WAVE"
};

struct WavSubchunkHeader {
    char     id[4];
    uint32_t size;
};

struct WavFmtChunk {
    uint16_t audioFormat;
    uint16_t numChannels;
    uint32_t sampleRate;
    uint32_t byteRate;
    uint16_t blockAlign;
    uint16_t bitsPerSample;
};
#pragma pack(pop)

bool LoadWavFromAsset(AAssetManager* mgr, const std::string& path, SoundBuffer& out) {
    AAsset* asset = AAssetManager_open(mgr, path.c_str(), AASSET_MODE_BUFFER);
    if (!asset) {
        LOGE("Failed to open asset: %s", path.c_str());
        return false;
    }

    off_t totalSize = AAsset_getLength(asset);
    const uint8_t* raw = static_cast<const uint8_t*>(AAsset_getBuffer(asset));
    if (!raw || totalSize < static_cast<off_t>(sizeof(WavRiffHeader))) {
        LOGE("Asset too small or null: %s", path.c_str());
        AAsset_close(asset);
        return false;
    }

    // Parse RIFF header
    const WavRiffHeader* riff = reinterpret_cast<const WavRiffHeader*>(raw);
    if (std::memcmp(riff->chunkId, "RIFF", 4) != 0 ||
        std::memcmp(riff->format, "WAVE", 4) != 0) {
        LOGE("Not a valid WAV file: %s", path.c_str());
        AAsset_close(asset);
        return false;
    }

    // Walk sub-chunks to find "fmt " and "data"
    const uint8_t* ptr = raw + sizeof(WavRiffHeader);
    const uint8_t* end = raw + totalSize;

    const WavFmtChunk* fmt    = nullptr;
    const uint8_t*     pcmData = nullptr;
    uint32_t           pcmSize = 0;

    while (ptr + sizeof(WavSubchunkHeader) <= end) {
        const WavSubchunkHeader* sub = reinterpret_cast<const WavSubchunkHeader*>(ptr);
        const uint8_t* subData = ptr + sizeof(WavSubchunkHeader);

        if (std::memcmp(sub->id, "fmt ", 4) == 0) {
            if (sub->size < sizeof(WavFmtChunk)) {
                LOGE("fmt chunk too small: %s", path.c_str());
                AAsset_close(asset);
                return false;
            }
            fmt = reinterpret_cast<const WavFmtChunk*>(subData);
        } else if (std::memcmp(sub->id, "data", 4) == 0) {
            pcmData = subData;
            pcmSize = sub->size;
        }

        // Advance to next chunk (aligned to 2 bytes per WAV spec)
        uint32_t advance = sizeof(WavSubchunkHeader) + sub->size;
        if (sub->size & 1) advance++;
        ptr += advance;
    }

    if (!fmt) {
        LOGE("Missing fmt chunk: %s", path.c_str());
        AAsset_close(asset);
        return false;
    }
    if (!pcmData || pcmSize == 0) {
        LOGE("Missing data chunk: %s", path.c_str());
        AAsset_close(asset);
        return false;
    }

    // Validate format
    if (fmt->audioFormat != 1) { // PCM = 1
        LOGE("Unsupported format (%u), need PCM: %s", fmt->audioFormat, path.c_str());
        AAsset_close(asset);
        return false;
    }
    if (fmt->bitsPerSample != 16) {
        LOGE("Unsupported bit depth (%u), need 16: %s", fmt->bitsPerSample, path.c_str());
        AAsset_close(asset);
        return false;
    }
    if (fmt->numChannels < 1 || fmt->numChannels > 2) {
        LOGE("Unsupported channel count (%u): %s", fmt->numChannels, path.c_str());
        AAsset_close(asset);
        return false;
    }

    // Ensure pcm data is within the asset buffer
    if (pcmData + pcmSize > end) {
        pcmSize = static_cast<uint32_t>(end - pcmData);
    }

    // Copy PCM data (asset buffer lifetime ends at AAsset_close)
    int32_t sampleCount = static_cast<int32_t>(pcmSize / sizeof(int16_t));
    int16_t* buffer = new int16_t[sampleCount];
    std::memcpy(buffer, pcmData, sampleCount * sizeof(int16_t));

    out.data        = buffer;
    out.sampleCount = sampleCount;
    out.sampleRate  = static_cast<int32_t>(fmt->sampleRate);
    out.channels    = static_cast<int32_t>(fmt->numChannels);

    AAsset_close(asset);
    LOGI("Loaded WAV: %s (%d samples, %d Hz, %d ch)",
         path.c_str(), sampleCount, out.sampleRate, out.channels);
    return true;
}

// Generate a sine wave tone
static SoundBuffer GenerateTone(float frequency, float durationSec, float volume = 0.8f, int sampleRate = 44100) {
    SoundBuffer buf;
    buf.sampleRate = sampleRate;
    buf.channels = 1;
    buf.sampleCount = static_cast<int32_t>(durationSec * sampleRate);
    buf.data = new int16_t[buf.sampleCount];

    for (int i = 0; i < buf.sampleCount; i++) {
        float t = static_cast<float>(i) / sampleRate;
        float envelope = 1.0f;
        // Quick fade out in last 10%
        float fadeStart = durationSec * 0.9f;
        if (t > fadeStart) {
            envelope = 1.0f - (t - fadeStart) / (durationSec - fadeStart);
        }
        float sample = sinf(2.0f * 3.14159265f * frequency * t) * volume * envelope;
        buf.data[i] = static_cast<int16_t>(sample * 32000.0f);
    }
    return buf;
}

// Generate noise burst (for gunshot-like sounds)
static SoundBuffer GenerateNoise(float durationSec, float volume = 0.9f, int sampleRate = 44100) {
    SoundBuffer buf;
    buf.sampleRate = sampleRate;
    buf.channels = 1;
    buf.sampleCount = static_cast<int32_t>(durationSec * sampleRate);
    buf.data = new int16_t[buf.sampleCount];

    uint32_t seed = 12345;
    for (int i = 0; i < buf.sampleCount; i++) {
        float t = static_cast<float>(i) / sampleRate;
        // Fast exponential decay
        float envelope = expf(-t * 15.0f) * volume;
        // Simple LCG pseudo-random noise
        seed = seed * 1103515245 + 12345;
        float noise = (static_cast<float>(seed & 0x7FFFFFFF) / 2147483647.0f) * 2.0f - 1.0f;
        buf.data[i] = static_cast<int16_t>(noise * envelope * 32000.0f);
    }
    return buf;
}

// Generate click sound
static SoundBuffer GenerateClick(float durationSec = 0.05f, float frequency = 2000.0f, int sampleRate = 44100) {
    SoundBuffer buf;
    buf.sampleRate = sampleRate;
    buf.channels = 1;
    buf.sampleCount = static_cast<int32_t>(durationSec * sampleRate);
    buf.data = new int16_t[buf.sampleCount];

    for (int i = 0; i < buf.sampleCount; i++) {
        float t = static_cast<float>(i) / sampleRate;
        float envelope = expf(-t * 80.0f);
        float sample = sinf(2.0f * 3.14159265f * frequency * t) * envelope * 0.7f;
        buf.data[i] = static_cast<int16_t>(sample * 32000.0f);
    }
    return buf;
}

// Check SLresult and log on failure
bool SLCheck(SLresult r, const char* msg) {
    if (r != SL_RESULT_SUCCESS) {
        LOGE("OpenSL ES error (%u): %s", static_cast<unsigned>(r), msg);
        return false;
    }
    return true;
}

} // anonymous namespace

// ─────────────────────────────────────────────────────────────────────────────
// Initialize / Shutdown
// ─────────────────────────────────────────────────────────────────────────────

bool AudioSystem::Initialize(AAssetManager* assetManager) {
    // Create engine
    SLresult r = slCreateEngine(&m_engineObject, 0, nullptr, 0, nullptr, nullptr);
    if (!SLCheck(r, "slCreateEngine")) return false;

    r = (*m_engineObject)->Realize(m_engineObject, SL_BOOLEAN_FALSE);
    if (!SLCheck(r, "engine Realize")) return false;

    r = (*m_engineObject)->GetInterface(m_engineObject, SL_IID_ENGINE, &m_engineEngine);
    if (!SLCheck(r, "GetInterface ENGINE")) return false;

    // Create output mix
    r = (*m_engineEngine)->CreateOutputMix(m_engineEngine, &m_outputMixObject,
                                           0, nullptr, nullptr);
    if (!SLCheck(r, "CreateOutputMix")) return false;

    r = (*m_outputMixObject)->Realize(m_outputMixObject, SL_BOOLEAN_FALSE);
    if (!SLCheck(r, "outputMix Realize")) return false;

    // Create voice pool
    for (int i = 0; i < MAX_VOICES; i++) {
        if (!CreateVoice(m_voices[i])) {
            LOGE("Failed to create voice %d", i);
            return false;
        }
    }

    // Load all game sounds
    LoadAllSounds(assetManager);

    LOGI("AudioSystem initialized (%d voices)", MAX_VOICES);
    return true;
}

void AudioSystem::Shutdown() {
    StopAll();

    // Destroy voices
    for (int i = 0; i < MAX_VOICES; i++) {
        DestroyVoice(m_voices[i]);
    }

    // Destroy output mix
    if (m_outputMixObject) {
        (*m_outputMixObject)->Destroy(m_outputMixObject);
        m_outputMixObject = nullptr;
    }

    // Destroy engine
    if (m_engineObject) {
        (*m_engineObject)->Destroy(m_engineObject);
        m_engineObject  = nullptr;
        m_engineEngine  = nullptr;
    }

    // Free sound buffers
    for (auto& [id, buf] : m_soundBuffers) {
        delete[] buf.data;
        buf.data = nullptr;
    }
    m_soundBuffers.clear();

    LOGI("AudioSystem shutdown");
}

// ─────────────────────────────────────────────────────────────────────────────
// Voice pool
// ─────────────────────────────────────────────────────────────────────────────

bool AudioSystem::CreateVoice(Voice& voice) {
    // Data source: buffer queue, 16-bit PCM mono 44100Hz (will re-enqueue per play)
    SLDataLocator_AndroidSimpleBufferQueue locBufq = {
        SL_DATALOCATOR_ANDROIDSIMPLEBUFFERQUEUE, 1
    };
    SLDataFormat_PCM formatPcm = {
        SL_DATAFORMAT_PCM,
        1,                                 // mono (we'll handle stereo panning via volume)
        SL_SAMPLINGRATE_44_1,
        SL_PCMSAMPLEFORMAT_FIXED_16,
        16,
        SL_SPEAKER_FRONT_CENTER,
        SL_BYTEORDER_LITTLEENDIAN
    };
    SLDataSource audioSrc = {&locBufq, &formatPcm};

    // Data sink: output mix
    SLDataLocator_OutputMix locOutmix = {SL_DATALOCATOR_OUTPUTMIX, m_outputMixObject};
    SLDataSink audioSnk = {&locOutmix, nullptr};

    // Create player with volume interface
    const SLInterfaceID ids[] = {SL_IID_BUFFERQUEUE, SL_IID_VOLUME};
    const SLboolean     req[] = {SL_BOOLEAN_TRUE,    SL_BOOLEAN_TRUE};

    SLresult r = (*m_engineEngine)->CreateAudioPlayer(
        m_engineEngine, &voice.playerObject, &audioSrc, &audioSnk,
        2, ids, req);
    if (!SLCheck(r, "CreateAudioPlayer")) return false;

    r = (*voice.playerObject)->Realize(voice.playerObject, SL_BOOLEAN_FALSE);
    if (!SLCheck(r, "player Realize")) return false;

    r = (*voice.playerObject)->GetInterface(voice.playerObject, SL_IID_PLAY,
                                            &voice.playerPlay);
    if (!SLCheck(r, "GetInterface PLAY")) return false;

    r = (*voice.playerObject)->GetInterface(voice.playerObject, SL_IID_BUFFERQUEUE,
                                            &voice.playerBufferQueue);
    if (!SLCheck(r, "GetInterface BUFFERQUEUE")) return false;

    r = (*voice.playerObject)->GetInterface(voice.playerObject, SL_IID_VOLUME,
                                            &voice.playerVolume);
    if (!SLCheck(r, "GetInterface VOLUME")) return false;

    voice.active     = false;
    voice.startOrder = 0;
    voice.currentSound = SoundId::Count;
    return true;
}

void AudioSystem::DestroyVoice(Voice& voice) {
    if (voice.playerObject) {
        (*voice.playerObject)->Destroy(voice.playerObject);
        voice.playerObject      = nullptr;
        voice.playerPlay        = nullptr;
        voice.playerBufferQueue = nullptr;
        voice.playerVolume      = nullptr;
    }
    voice.active = false;
}

int AudioSystem::AcquireVoice() {
    // First pass: find an inactive voice
    for (int i = 0; i < MAX_VOICES; i++) {
        if (!m_voices[i].active) {
            return i;
        }
        // Check if the voice finished playing
        SLuint32 state = 0;
        (*m_voices[i].playerPlay)->GetPlayState(m_voices[i].playerPlay, &state);
        if (state != SL_PLAYSTATE_PLAYING) {
            m_voices[i].active = false;
            return i;
        }
    }

    // All busy — steal the oldest voice
    int oldest = 0;
    uint64_t oldestOrder = m_voices[0].startOrder;
    for (int i = 1; i < MAX_VOICES; i++) {
        if (m_voices[i].startOrder < oldestOrder) {
            oldestOrder = m_voices[i].startOrder;
            oldest = i;
        }
    }

    // Stop the stolen voice
    (*m_voices[oldest].playerPlay)->SetPlayState(m_voices[oldest].playerPlay,
                                                  SL_PLAYSTATE_STOPPED);
    (*m_voices[oldest].playerBufferQueue)->Clear(m_voices[oldest].playerBufferQueue);
    m_voices[oldest].active = false;
    return oldest;
}

// ─────────────────────────────────────────────────────────────────────────────
// Sound loading
// ─────────────────────────────────────────────────────────────────────────────

bool AudioSystem::LoadSound(SoundId id, const std::string& assetPath, AAssetManager* mgr) {
    // Free existing buffer if reloading
    auto it = m_soundBuffers.find(id);
    if (it != m_soundBuffers.end()) {
        delete[] it->second.data;
        m_soundBuffers.erase(it);
    }

    SoundBuffer buf{};
    if (!LoadWavFromAsset(mgr, assetPath, buf)) {
        return false;
    }

    m_soundBuffers[id] = buf;
    return true;
}

void AudioSystem::LoadAllSounds(AAssetManager* mgr) {
    struct SoundEntry {
        SoundId     id;
        const char* path;
    };

    static const SoundEntry entries[] = {
        { SoundId::Gunshot,      "sounds/gunshot_9mm.wav"   },
        { SoundId::DryFire,      "sounds/dry_fire.wav"      },
        { SoundId::BrassEject,   "sounds/brass_eject.wav"   },
        { SoundId::MagOut,       "sounds/mag_out.wav"       },
        { SoundId::MagIn,        "sounds/mag_in.wav"        },
        { SoundId::SlideRelease, "sounds/slide_release.wav" },
        { SoundId::SteelHit,     "sounds/steel_hit.wav"     },
        { SoundId::SteelFall,    "sounds/steel_fall.wav"    },
        { SoundId::PaperHit,     "sounds/paper_hit.wav"     },
        { SoundId::Beeper,       "sounds/beeper.wav"        },
        { SoundId::ParTime,      "sounds/par_time.wav"      },
        { SoundId::RangeHot,     "sounds/range_hot.wav"     },
        { SoundId::RangeCold,    "sounds/range_cold.wav"    },
    };

    for (const auto& e : entries) {
        if (!LoadSound(e.id, e.path, mgr)) {
            LOGE("Warning: could not load %s (will be silent)", e.path);
        }
    }

    // Generate procedural fallback sounds for any that failed to load from assets
    auto ensureSound = [this](SoundId id, SoundBuffer buf) {
        if (m_soundBuffers.find(id) == m_soundBuffers.end()) {
            m_soundBuffers[id] = buf;
            LOGI("Generated procedural fallback for sound %d", static_cast<int>(id));
        }
    };

    ensureSound(SoundId::Gunshot,      GenerateNoise(0.15f, 0.9f));
    ensureSound(SoundId::DryFire,      GenerateClick(0.03f, 3000.0f));
    ensureSound(SoundId::BrassEject,   GenerateClick(0.04f, 4000.0f));
    ensureSound(SoundId::MagOut,       GenerateClick(0.08f, 1500.0f));
    ensureSound(SoundId::MagIn,        GenerateClick(0.06f, 2000.0f));
    ensureSound(SoundId::SlideRelease, GenerateClick(0.05f, 2500.0f));
    ensureSound(SoundId::SteelHit,     GenerateNoise(0.2f, 0.7f));
    ensureSound(SoundId::SteelFall,    GenerateNoise(0.4f, 0.5f));
    ensureSound(SoundId::PaperHit,     GenerateNoise(0.08f, 0.5f));
    ensureSound(SoundId::Beeper,       GenerateTone(2800.0f, 0.3f, 0.9f));
    ensureSound(SoundId::ParTime,      GenerateTone(2000.0f, 0.5f, 0.8f));
    ensureSound(SoundId::RangeHot,     GenerateTone(1000.0f, 0.8f, 0.6f));
    ensureSound(SoundId::RangeCold,    GenerateTone(500.0f, 0.8f, 0.6f));
}

// ─────────────────────────────────────────────────────────────────────────────
// Playback
// ─────────────────────────────────────────────────────────────────────────────

void AudioSystem::Play(SoundId id) {
    auto it = m_soundBuffers.find(id);
    if (it == m_soundBuffers.end()) return;

    const SoundBuffer& buf = it->second;
    int vi = AcquireVoice();
    Voice& voice = m_voices[vi];

    // Stop and clear any previous buffer
    (*voice.playerPlay)->SetPlayState(voice.playerPlay, SL_PLAYSTATE_STOPPED);
    (*voice.playerBufferQueue)->Clear(voice.playerBufferQueue);

    // Reset volume to max (0 mB = unity gain)
    if (voice.playerVolume) {
        (*voice.playerVolume)->SetVolumeLevel(voice.playerVolume, 0);
        (*voice.playerVolume)->SetStereoPosition(voice.playerVolume, 0);
    }

    // Enqueue PCM data
    SLresult r = (*voice.playerBufferQueue)->Enqueue(
        voice.playerBufferQueue,
        buf.data,
        static_cast<SLuint32>(buf.sampleCount * sizeof(int16_t)));
    if (!SLCheck(r, "Enqueue")) return;

    // Play
    r = (*voice.playerPlay)->SetPlayState(voice.playerPlay, SL_PLAYSTATE_PLAYING);
    if (!SLCheck(r, "SetPlayState PLAYING")) return;

    voice.active       = true;
    voice.startOrder   = m_voiceCounter++;
    voice.currentSound = id;
}

void AudioSystem::Play3D(SoundId id,
                         const glm::vec3& position,
                         const glm::vec3& listenerPos,
                         const glm::vec3& listenerFwd) {
    auto it = m_soundBuffers.find(id);
    if (it == m_soundBuffers.end()) return;

    const SoundBuffer& buf = it->second;
    int vi = AcquireVoice();
    Voice& voice = m_voices[vi];

    // Stop and clear
    (*voice.playerPlay)->SetPlayState(voice.playerPlay, SL_PLAYSTATE_STOPPED);
    (*voice.playerBufferQueue)->Clear(voice.playerBufferQueue);

    // Apply spatial attenuation and panning
    ApplySpatial(voice, position, listenerPos, listenerFwd);

    // Enqueue
    SLresult r = (*voice.playerBufferQueue)->Enqueue(
        voice.playerBufferQueue,
        buf.data,
        static_cast<SLuint32>(buf.sampleCount * sizeof(int16_t)));
    if (!SLCheck(r, "Enqueue 3D")) return;

    r = (*voice.playerPlay)->SetPlayState(voice.playerPlay, SL_PLAYSTATE_PLAYING);
    if (!SLCheck(r, "SetPlayState PLAYING 3D")) return;

    voice.active       = true;
    voice.startOrder   = m_voiceCounter++;
    voice.currentSound = id;
}

void AudioSystem::ApplySpatial(Voice& voice,
                               const glm::vec3& srcPos,
                               const glm::vec3& listenerPos,
                               const glm::vec3& listenerFwd) {
    if (!voice.playerVolume) return;

    glm::vec3 toSource = srcPos - listenerPos;
    float distance = glm::length(toSource);

    // Volume attenuation: 1.0 / (1.0 + distance * 0.1)
    float gain = 1.0f / (1.0f + distance * 0.1f);
    gain = glm::clamp(gain, 0.0f, 1.0f);

    // Convert linear gain to millibels: mB = 2000 * log10(gain)
    // OpenSL ES volume is in millibels (SLmillibel), 0 = max, negative = quieter
    SLmillibel volumeMb = 0;
    if (gain < 0.001f) {
        volumeMb = SL_MILLIBEL_MIN;
    } else {
        volumeMb = static_cast<SLmillibel>(2000.0f * std::log10(gain));
        if (volumeMb < SL_MILLIBEL_MIN) volumeMb = SL_MILLIBEL_MIN;
    }
    (*voice.playerVolume)->SetVolumeLevel(voice.playerVolume, volumeMb);

    // Stereo panning based on angle to listener
    // Listener right vector = cross(listenerFwd, up)
    glm::vec3 up(0.0f, 1.0f, 0.0f);
    glm::vec3 fwdNorm = glm::length(listenerFwd) > 0.001f
                            ? glm::normalize(listenerFwd)
                            : glm::vec3(0.0f, 0.0f, -1.0f);
    glm::vec3 right = glm::normalize(glm::cross(fwdNorm, up));

    // Pan: dot product of direction-to-source with listener right vector
    // Result in [-1, 1]: -1 = full left, +1 = full right
    float pan = 0.0f;
    if (distance > 0.001f) {
        glm::vec3 dirNorm = toSource / distance;
        pan = glm::dot(dirNorm, right);
        pan = glm::clamp(pan, -1.0f, 1.0f);
    }

    // OpenSL ES stereo position: -1000 (left) to +1000 (right)
    SLpermille stereoPan = static_cast<SLpermille>(pan * 1000.0f);
    (*voice.playerVolume)->SetStereoPosition(voice.playerVolume, stereoPan);
}

void AudioSystem::SetListenerPose(const glm::vec3& position, const glm::quat& orientation) {
    m_listenerPos = position;
    m_listenerOri = orientation;
}

void AudioSystem::StopAll() {
    for (int i = 0; i < MAX_VOICES; i++) {
        if (m_voices[i].playerPlay) {
            (*m_voices[i].playerPlay)->SetPlayState(m_voices[i].playerPlay,
                                                     SL_PLAYSTATE_STOPPED);
        }
        if (m_voices[i].playerBufferQueue) {
            (*m_voices[i].playerBufferQueue)->Clear(m_voices[i].playerBufferQueue);
        }
        m_voices[i].active       = false;
        m_voices[i].currentSound = SoundId::Count;
    }
}

} // namespace ipsc
