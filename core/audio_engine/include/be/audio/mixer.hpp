#ifndef BE_AUDIO_MIXER_HPP
#define BE_AUDIO_MIXER_HPP

/* ============================================================================
 * Basicengine - audio: software mixer
 * ----------------------------------------------------------------------------
 * Fixed voice pool with per-voice gain, pitch, loop, and spatialization.
 * Bus hierarchy: Voice -> Bus (Music / SFX / Voice) -> Master.
 *
 * Threading model
 * ---------------
 *  - Structural operations (play / stop / pause / resume / mix) are
 *    serialized by an internal mutex. The platform layer must therefore
 *    call mix() and play()/stop() from one thread at a time.
 *  - "Hot" parameter updates (setSourceGain, setSourcePitch,
 *    setSourceLoop, setSourcePosition, setSourceVelocity) write to
 *    std::atomic fields and may be called from any thread without
 *    blocking. mix() reads those atomics with relaxed ordering.
 *  - Master and per-bus gains are atomic; they can be changed from UI
 *    threads freely.
 *
 * Rule 1: no OS headers in core/.
 * ========================================================================== */

#include "be/audio/audio_types.hpp"
#include "be/audio/spatial.hpp"
#include "platform/export.h"

#include <atomic>
#include <cstdint>
#include <memory>
#include <mutex>
#include <vector>

namespace be {
namespace audio {

using SourceId = uint32_t;
constexpr SourceId INVALID_SOURCE_ID = 0xFFFFFFFFu;

enum class BusType : uint32_t {
    Master = 0,
    Music  = 1,
    SFX    = 2,
    Voice  = 3,   // dedicated bus for spatialized sources
    Count  = 4
};

struct MixerConfig {
    int   maxVoices          = 32;
    float masterGain         = 1.0f;
    float musicBusGain       = 0.8f;
    float sfxBusGain         = 1.0f;
    float voiceBusGain       = 1.0f;
};

struct PlayParams {
    std::shared_ptr<const AudioClip> clip;
    float   gain   = 1.0f;
    float   pitch  = 1.0f;
    bool    loop   = false;
    BusType bus    = BusType::SFX;

    /* Spatialization: when true the mixer applies 3D attenuation and
     * equal-power stereo panning using the current Listener. */
    bool       spatialize  = false;
    math::Vec3 position    { 0.0f, 0.0f, 0.0f };
    math::Vec3 velocity    { 0.0f, 0.0f, 0.0f };
    float      minDistance = 1.0f;
    float      maxDistance = 100.0f;
    float      rolloff     = 1.0f;
};

class BE_API AudioMixer {
public:
    AudioMixer();
    ~AudioMixer();

    AudioMixer(const AudioMixer&)            = delete;
    AudioMixer& operator=(const AudioMixer&) = delete;

    void init(const MixerConfig& cfg);
    void shutdown();

    // ---- Playback ---------------------------------------------------------
    SourceId play(const PlayParams& params);
    SourceId playSfx(const AudioClip* clip, float gain = 1.0f,
                     bool loop = false);
    SourceId playMusic(const AudioClip* clip, float gain = 1.0f,
                       bool loop = true);

    void stop(SourceId id);
    void stopAll();
    void pause(SourceId id);
    void resume(SourceId id);
    void setPaused(SourceId id, bool paused);

    // ---- Parameter updates (lock-free, safe from any thread) -------------
    void setSourceGain(SourceId id, float gain);
    void setSourcePitch(SourceId id, float pitch);
    void setSourceLoop(SourceId id, bool loop);
    void setSourcePosition(SourceId id, const math::Vec3& pos);
    void setSourceVelocity(SourceId id, const math::Vec3& vel);

    PlaybackState state(SourceId id) const;
    bool          isPlaying(SourceId id) const;

    // ---- Bus gains -------------------------------------------------------
    void  setMasterGain(float g);
    void  setBusGain(BusType bus, float g);
    float getMasterGain() const;
    float getBusGain(BusType bus) const;

    // ---- Listener --------------------------------------------------------
    void     setListener(const Listener& listener);
    Listener listener() const;

    // ---- Stats -----------------------------------------------------------
    int activeVoiceCount() const;
    int maxVoices() const { return m_maxVoices; }

    // ---- Mixing ----------------------------------------------------------
    /* Fill `output` with `frames` frames at `channels` channels (1 or 2).
     * Called from the audio callback (or manually in tests). */
    void mix(float* output, size_t frames, uint32_t channels);

private:
    struct Voice {
        // ---- Atomic hot parameters (any thread) ----
        std::atomic<float>    gain{ 1.0f };
        std::atomic<float>    pitch{ 1.0f };
        std::atomic<bool>     loop{ false };
        std::atomic<bool>     paused{ false };
        std::atomic<bool>     spatial{ false };
        std::atomic<uint32_t> bus{ 0 };

        std::atomic<float> posX{ 0.0f }, posY{ 0.0f }, posZ{ 0.0f };
        std::atomic<float> velX{ 0.0f }, velY{ 0.0f }, velZ{ 0.0f };
        std::atomic<float> minDist{ 1.0f }, maxDist{ 100.0f }, rolloff{ 1.0f };

        // ---- Mutex-protected structural state ----
        std::shared_ptr<const AudioClip> clip;
        double   cursor   = 0.0;
        bool     active   = false;
        uint64_t playTick = 0;
    };

    int  allocateVoice();
    void mixVoice(Voice& v, float* out, size_t frames, uint32_t outChannels,
                  float totalGain, float panLeft, float panRight,
                  float pitch, bool loop, bool spatial);

    std::unique_ptr<Voice[]> m_voices;
    int                      m_maxVoices  = 32;
    uint64_t                 m_nextTick   = 0;
    mutable std::mutex       m_mutex;

    std::atomic<float> m_masterGain{ 1.0f };
    std::atomic<float> m_busGains[static_cast<size_t>(BusType::Count)];

    // Listener state (atomic snapshot of the most recent setListener()).
    std::atomic<float> m_listenerPosX{ 0.0f }, m_listenerPosY{ 0.0f }, m_listenerPosZ{ 0.0f };
    std::atomic<float> m_listenerFwdX{ 0.0f }, m_listenerFwdY{ 0.0f }, m_listenerFwdZ{ -1.0f };
    std::atomic<float> m_listenerUpX { 0.0f }, m_listenerUpY { 1.0f }, m_listenerUpZ {  0.0f };
};

} // namespace audio
} // namespace be

#endif // BE_AUDIO_MIXER_HPP
