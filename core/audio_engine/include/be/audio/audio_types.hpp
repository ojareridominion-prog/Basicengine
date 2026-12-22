#ifndef BE_AUDIO_TYPES_HPP
#define BE_AUDIO_TYPES_HPP

/* ============================================================================
 * Basicengine - audio: shared types
 * ----------------------------------------------------------------------------
 * Pure C++17, zero OS / JNI / Win32 / Cocoa / Metal / ObjC headers (Rule 1).
 * All audio modules depend only on this header and be/math/types.hpp.
 * ========================================================================== */

#include "be/math/types.hpp"
#include "platform/export.h"

#include <cstdint>
#include <vector>

namespace be {
namespace audio {

// Recognized raw sample formats when decoding PCM sources.
enum class SampleFormat : uint32_t {
    PCM8 = 0,
    PCM16,
    PCM24,
    PCM32,
    F32
};

/* Decoded audio data, interleaved float32 in [-1, 1]. Mixer consumes this
 * directly. The sampleRate and channels describe the clip's native format;
 * the mixer resamples to the device format at mix time. */
struct AudioClip {
    std::vector<float> samples;
    uint32_t sampleRate = 44100;
    uint32_t channels   = 2;

    uint64_t frameCount() const {
        return channels ? (static_cast<uint64_t>(samples.size()) / channels) : 0;
    }
    float duration() const {
        return sampleRate ? static_cast<float>(frameCount()) /
                            static_cast<float>(sampleRate) : 0.0f;
    }
    bool isEmpty() const { return samples.empty(); }
    void clear()        { samples.clear(); }
};

enum class PlaybackState : uint32_t {
    Stopped = 0,
    Playing,
    Paused
};

} // namespace audio
} // namespace be

#endif // BE_AUDIO_TYPES_HPP
