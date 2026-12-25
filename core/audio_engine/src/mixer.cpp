/* ============================================================================
 * Basicengine - audio: software mixer
 * ----------------------------------------------------------------------------
 * Rule 1: no OS headers.
 * ========================================================================== */

#include "be/audio/mixer.hpp"

#include <cmath>
#include <cstring>

namespace be {
namespace audio {

// ============================================================================
// Construction / lifecycle
// ============================================================================

AudioMixer::AudioMixer() {
    for (auto& b : m_busGains) b.store(1.0f, std::memory_order_relaxed);
}

AudioMixer::~AudioMixer() {
    shutdown();
}

void AudioMixer::init(const MixerConfig& cfg) {
    shutdown();

    m_maxVoices = (cfg.maxVoices > 0) ? cfg.maxVoices : 32;
    m_voices    = std::make_unique<Voice[]>(static_cast<size_t>(m_maxVoices));

    m_masterGain.store(cfg.masterGain, std::memory_order_relaxed);
    m_busGains[static_cast<size_t>(BusType::Master)].store(cfg.masterGain, std::memory_order_relaxed);
    m_busGains[static_cast<size_t>(BusType::Music )].store(cfg.musicBusGain, std::memory_order_relaxed);
    m_busGains[static_cast<size_t>(BusType::SFX   )].store(cfg.sfxBusGain, std::memory_order_relaxed);
    m_busGains[static_cast<size_t>(BusType::Voice )].store(cfg.voiceBusGain, std::memory_order_relaxed);

    m_nextTick = 0;
}

void AudioMixer::shutdown() {
    std::lock_guard<std::mutex> lock(m_mutex);
    if (m_voices) {
        for (int i = 0; i < m_maxVoices; ++i) {
            m_voices[i].active = false;
            m_voices[i].clip.reset();
            m_voices[i].cursor = 0.0;
        }
    }
    m_voices.reset();
    m_maxVoices = 0;
}

// ============================================================================
// Voice allocation
// ============================================================================

int AudioMixer::allocateVoice() {
    // Prefer a free slot.
    for (int i = 0; i < m_maxVoices; ++i) {
        if (!m_voices[i].active) return i;
    }
    // All busy: steal the oldest (lowest playTick).
    int      oldestIdx  = 0;
    uint64_t oldestTick = m_voices[0].playTick;
    for (int i = 1; i < m_maxVoices; ++i) {
        if (m_voices[i].playTick < oldestTick) {
            oldestTick = m_voices[i].playTick;
            oldestIdx  = i;
        }
    }
    return oldestIdx;
}

// ============================================================================
// Playback
// ============================================================================

SourceId AudioMixer::play(const PlayParams& params) {
    if (!params.clip || params.clip->isEmpty()) return INVALID_SOURCE_ID;

    std::lock_guard<std::mutex> lock(m_mutex);
    if (!m_voices) return INVALID_SOURCE_ID;

    const int idx = allocateVoice();
    Voice& v = m_voices[idx];

    // Reset structural state while the slot is inactive.
    v.active   = false;
    v.cursor   = 0.0;
    v.playTick = m_nextTick++;
    v.clip     = params.clip;

    // Set parameters.
    v.gain.store(params.gain, std::memory_order_relaxed);
    v.pitch.store(params.pitch, std::memory_order_relaxed);
    v.loop.store(params.loop, std::memory_order_relaxed);
    v.paused.store(false, std::memory_order_relaxed);
    v.spatial.store(params.spatialize, std::memory_order_relaxed);
    v.bus.store(static_cast<uint32_t>(params.bus), std::memory_order_relaxed);

    v.posX.store(params.position.x, std::memory_order_relaxed);
    v.posY.store(params.position.y, std::memory_order_relaxed);
    v.posZ.store(params.position.z, std::memory_order_relaxed);
    v.velX.store(params.velocity.x, std::memory_order_relaxed);
    v.velY.store(params.velocity.y, std::memory_order_relaxed);
    v.velZ.store(params.velocity.z, std::memory_order_relaxed);
    v.minDist.store(params.minDistance, std::memory_order_relaxed);
    v.maxDist.store(params.maxDistance, std::memory_order_relaxed);
    v.rolloff.store(params.rolloff, std::memory_order_relaxed);

    // Activate last so mix() sees fully-initialized state.
    v.active = true;
    return static_cast<SourceId>(idx);
}

SourceId AudioMixer::playSfx(const AudioClip* clip, float gain, bool loop) {
    PlayParams p;
    // Non-owning: caller's clip must outlive this voice's playback.
    // The no-op deleter prevents double-free; it does not extend lifetime.
    p.clip = std::shared_ptr<const AudioClip>(clip, [](const AudioClip*){});
    p.gain = gain;
    p.loop = loop;
    p.bus  = BusType::SFX;
    return play(p);
}

SourceId AudioMixer::playMusic(const AudioClip* clip, float gain, bool loop) {
    PlayParams p;
    // Non-owning: caller's clip must outlive this voice's playback.
    // The no-op deleter prevents double-free; it does not extend lifetime.
    p.clip = std::shared_ptr<const AudioClip>(clip, [](const AudioClip*){});
    p.gain = gain;
    p.loop = loop;
    p.bus  = BusType::Music;
    return play(p);
}

void AudioMixer::stop(SourceId id) {
    std::lock_guard<std::mutex> lock(m_mutex);
    if (!m_voices || id >= static_cast<SourceId>(m_maxVoices)) return;
    Voice& v = m_voices[id];
    v.active = false;
    v.clip.reset();
    v.cursor = 0.0;
}

void AudioMixer::stopAll() {
    std::lock_guard<std::mutex> lock(m_mutex);
    if (!m_voices) return;
    for (int i = 0; i < m_maxVoices; ++i) {
        m_voices[i].active = false;
        m_voices[i].clip.reset();
        m_voices[i].cursor = 0.0;
    }
}

void AudioMixer::pause(SourceId id) { setPaused(id, true); }
void AudioMixer::resume(SourceId id) { setPaused(id, false); }

void AudioMixer::setPaused(SourceId id, bool paused) {
    if (!m_voices || id >= static_cast<SourceId>(m_maxVoices)) return;
    m_voices[id].paused.store(paused, std::memory_order_relaxed);
}

// ============================================================================
// Parameter updates (lock-free, safe from any thread)
// ============================================================================

void AudioMixer::setSourceGain(SourceId id, float gain) {
    if (!m_voices || id >= static_cast<SourceId>(m_maxVoices)) return;
    m_voices[id].gain.store(gain, std::memory_order_relaxed);
}

void AudioMixer::setSourcePitch(SourceId id, float pitch) {
    if (!m_voices || id >= static_cast<SourceId>(m_maxVoices)) return;
    m_voices[id].pitch.store(pitch, std::memory_order_relaxed);
}

void AudioMixer::setSourceLoop(SourceId id, bool loop) {
    if (!m_voices || id >= static_cast<SourceId>(m_maxVoices)) return;
    m_voices[id].loop.store(loop, std::memory_order_relaxed);
}

void AudioMixer::setSourcePosition(SourceId id, const math::Vec3& pos) {
    if (!m_voices || id >= static_cast<SourceId>(m_maxVoices)) return;
    Voice& v = m_voices[id];
    v.posX.store(pos.x, std::memory_order_relaxed);
    v.posY.store(pos.y, std::memory_order_relaxed);
    v.posZ.store(pos.z, std::memory_order_relaxed);
}

void AudioMixer::setSourceVelocity(SourceId id, const math::Vec3& vel) {
    if (!m_voices || id >= static_cast<SourceId>(m_maxVoices)) return;
    Voice& v = m_voices[id];
    v.velX.store(vel.x, std::memory_order_relaxed);
    v.velY.store(vel.y, std::memory_order_relaxed);
    v.velZ.store(vel.z, std::memory_order_relaxed);
}

// ============================================================================
// State queries
// ============================================================================

PlaybackState AudioMixer::state(SourceId id) const {
    if (!m_voices || id >= static_cast<SourceId>(m_maxVoices)) {
        return PlaybackState::Stopped;
    }
    const Voice& v = m_voices[id];
    if (!v.active) return PlaybackState::Stopped;
    return v.paused.load(std::memory_order_relaxed)
           ? PlaybackState::Paused
           : PlaybackState::Playing;
}

bool AudioMixer::isPlaying(SourceId id) const {
    return state(id) == PlaybackState::Playing;
}

int AudioMixer::activeVoiceCount() const {
    if (!m_voices) return 0;
    int count = 0;
    for (int i = 0; i < m_maxVoices; ++i) {
        if (m_voices[i].active) ++count;
    }
    return count;
}

// ============================================================================
// Bus gains
// ============================================================================

void AudioMixer::setMasterGain(float g) {
    m_masterGain.store(g, std::memory_order_relaxed);
}

void AudioMixer::setBusGain(BusType bus, float g) {
    const size_t i = static_cast<size_t>(bus);
    if (i < static_cast<size_t>(BusType::Count)) {
        m_busGains[i].store(g, std::memory_order_relaxed);
        if (bus == BusType::Master) {
            m_masterGain.store(g, std::memory_order_relaxed);
        }
    }
}

float AudioMixer::getMasterGain() const {
    return m_masterGain.load(std::memory_order_relaxed);
}

float AudioMixer::getBusGain(BusType bus) const {
    const size_t i = static_cast<size_t>(bus);
    if (i >= static_cast<size_t>(BusType::Count)) return 1.0f;
    return m_busGains[i].load(std::memory_order_relaxed);
}

// ============================================================================
// Listener
// ============================================================================

void AudioMixer::setListener(const Listener& listener) {
    m_listenerPosX.store(listener.position.x, std::memory_order_relaxed);
    m_listenerPosY.store(listener.position.y, std::memory_order_relaxed);
    m_listenerPosZ.store(listener.position.z, std::memory_order_relaxed);

    m_listenerFwdX.store(listener.forward.x, std::memory_order_relaxed);
    m_listenerFwdY.store(listener.forward.y, std::memory_order_relaxed);
    m_listenerFwdZ.store(listener.forward.z, std::memory_order_relaxed);

    m_listenerUpX.store(listener.up.x, std::memory_order_relaxed);
    m_listenerUpY.store(listener.up.y, std::memory_order_relaxed);
    m_listenerUpZ.store(listener.up.z, std::memory_order_relaxed);
}

Listener AudioMixer::listener() const {
    Listener l;
    l.position = { m_listenerPosX.load(std::memory_order_relaxed),
                   m_listenerPosY.load(std::memory_order_relaxed),
                   m_listenerPosZ.load(std::memory_order_relaxed) };
    l.forward  = { m_listenerFwdX.load(std::memory_order_relaxed),
                   m_listenerFwdY.load(std::memory_order_relaxed),
                   m_listenerFwdZ.load(std::memory_order_relaxed) };
    l.up       = { m_listenerUpX.load(std::memory_order_relaxed),
                   m_listenerUpY.load(std::memory_order_relaxed),
                   m_listenerUpZ.load(std::memory_order_relaxed) };
    return l;
}

// ============================================================================
// Mixing
// ============================================================================

void AudioMixer::mix(float* output, size_t frames, uint32_t channels) {
    if (!output || frames == 0 || channels == 0) return;

    // Zero the output buffer.
    std::memset(output, 0, frames * channels * sizeof(float));

    std::lock_guard<std::mutex> lock(m_mutex);
    if (!m_voices) return;

    const float masterGain = m_masterGain.load(std::memory_order_relaxed);
    const Listener lst = listener();

    for (int vi = 0; vi < m_maxVoices; ++vi) {
        Voice& v = m_voices[vi];
        if (!v.active) continue;
        if (v.paused.load(std::memory_order_relaxed)) continue;
        if (!v.clip || v.clip->isEmpty()) continue;

        const uint32_t busIdx = v.bus.load(std::memory_order_relaxed);
        const float busGain = (busIdx < static_cast<uint32_t>(BusType::Count))
                              ? m_busGains[busIdx].load(std::memory_order_relaxed)
                              : 1.0f;

        const float voiceGain = v.gain.load(std::memory_order_relaxed);
        const float pitch     = v.pitch.load(std::memory_order_relaxed);
        const float effectivePitch = (pitch < 0.0f) ? 0.0f : pitch;
        const bool  loop      = v.loop.load(std::memory_order_relaxed);
        const bool  spatial   = v.spatial.load(std::memory_order_relaxed);

        float distanceGain = 1.0f;
        float panLeft      = 1.0f;
        float panRight     = 1.0f;

        if (spatial) {
            SpatialSource src;
            src.position = { v.posX.load(std::memory_order_relaxed),
                             v.posY.load(std::memory_order_relaxed),
                             v.posZ.load(std::memory_order_relaxed) };
            src.velocity = { v.velX.load(std::memory_order_relaxed),
                             v.velY.load(std::memory_order_relaxed),
                             v.velZ.load(std::memory_order_relaxed) };
            src.minDistance = v.minDist.load(std::memory_order_relaxed);
            src.maxDistance = v.maxDist.load(std::memory_order_relaxed);
            src.rolloff     = v.rolloff.load(std::memory_order_relaxed);

            const SpatialOutput so = computeSpatial(lst, src);
            distanceGain = so.gain;
            panLeft      = so.panLeft;
            panRight     = so.panRight;
        }

        float busGainForVoice = busGain;
        if (busIdx == static_cast<uint32_t>(BusType::Master)) {
            // Master bus contributes masterGain already via `masterGain` below.
            busGainForVoice = 1.0f;
        }

        const float totalGain = masterGain * busGainForVoice * voiceGain * distanceGain;
        mixVoice(v, output, frames, channels, totalGain, panLeft, panRight,
                 effectivePitch, loop, spatial);
    }
}

void AudioMixer::mixVoice(Voice& v, float* out, size_t frames,
                          uint32_t outCh, float totalGain,
                          float panLeft, float panRight,
                          float pitch, bool loop, bool spatial) {
    const AudioClip* clip = v.clip.get();
    if (!clip || clip->isEmpty()) { v.active = false; return; }

    const uint32_t clipCh     = clip->channels;
    const uint64_t clipFrames = clip->frameCount();
    if (clipFrames == 0) { v.active = false; return; }

    const float* src = clip->samples.data();

    for (size_t i = 0; i < frames; ++i) {
        if (v.cursor >= static_cast<double>(clipFrames)) {
            if (loop) {
                v.cursor = std::fmod(v.cursor, static_cast<double>(clipFrames));
            } else {
                v.active = false;
                return;
            }
        }

        const uint64_t f0 = static_cast<uint64_t>(v.cursor);
        const uint64_t f1 = (f0 + 1 < clipFrames) ? (f0 + 1) : f0;
        const float    frac = static_cast<float>(v.cursor - static_cast<double>(f0));

        float sL, sR;
        if (clipCh == 1) {
            const float s0 = src[f0];
            const float s1 = src[f1];
            sL = sR = s0 + (s1 - s0) * frac;
        } else {
            const float l0 = src[f0 * 2 + 0];
            const float l1 = src[f1 * 2 + 0];
            const float r0 = src[f0 * 2 + 1];
            const float r1 = src[f1 * 2 + 1];
            sL = l0 + (l1 - l0) * frac;
            sR = r0 + (r1 - r0) * frac;
        }

        if (spatial) {
            const float mono = (sL + sR) * 0.5f;
            sL = mono * panLeft;
            sR = mono * panRight;
        }

        sL *= totalGain;
        sR *= totalGain;

        if (outCh == 1) {
            out[i] += (sL + sR) * 0.5f;
        } else {
            out[i * 2 + 0] += sL;
            out[i * 2 + 1] += sR;
        }

        v.cursor += static_cast<double>(pitch);
    }
}

} // namespace audio
} // namespace be
