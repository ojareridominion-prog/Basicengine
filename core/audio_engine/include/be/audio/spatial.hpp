#ifndef BE_AUDIO_SPATIAL_HPP
#define BE_AUDIO_SPATIAL_HPP

/* ============================================================================
 * Basicengine - audio: 3D spatialization
 * ----------------------------------------------------------------------------
 * Distance attenuation (inverse-clamped) and equal-power stereo panning.
 * No OS headers (Rule 1).
 * ========================================================================== */

#include "be/math/types.hpp"
#include "platform/export.h"

namespace be {
namespace audio {

struct Listener {
    math::Vec3 position{ 0.0f, 0.0f,  0.0f };
    math::Vec3 forward { 0.0f, 0.0f, -1.0f };
    math::Vec3 up      { 0.0f, 1.0f,  0.0f };
    math::Vec3 velocity{ 0.0f, 0.0f,  0.0f };  // reserved for Doppler
};

struct SpatialSource {
    math::Vec3 position{ 0.0f, 0.0f, 0.0f };
    math::Vec3 velocity{ 0.0f, 0.0f, 0.0f };  // reserved for Doppler
    float minDistance = 1.0f;    // full volume below this
    float maxDistance = 100.0f;  // silent beyond this
    float rolloff     = 1.0f;    // inverse-distance rolloff factor
};

struct SpatialOutput {
    float gain     = 1.0f;  // distance attenuation in [0, 1]
    float panLeft  = 1.0f;  // equal-power L gain in [0, 1]
    float panRight = 1.0f;  // equal-power R gain in [0, 1]
};

/* Compute attenuation and panning for a source against a listener.
 *
 * Attenuation model (inverse-clamped):
 *   d <= minDistance : gain = 1
 *   d >= maxDistance : gain = 0
 *   else             : gain = minDistance / (minDistance + rolloff*(d-minDistance))
 *
 * Panning:
 *   listenerRight = normalize(cross(forward, up))
 *   dir           = normalize(source.position - listener.position)
 *   pan           = dot(dir, listenerRight)          (in [-1, 1])
 *   gainL = cos((pan + 1) * PI / 4)
 *   gainR = sin((pan + 1) * PI / 4)
 */
BE_API SpatialOutput computeSpatial(const Listener& listener,
                                    const SpatialSource& source);

/* Convenience overload with explicit distance parameters. */
BE_API SpatialOutput computeSpatial(const Listener& listener,
                                    const math::Vec3& sourcePosition,
                                    float minDistance,
                                    float maxDistance,
                                    float rolloff);

} // namespace audio
} // namespace be

#endif // BE_AUDIO_SPATIAL_HPP
