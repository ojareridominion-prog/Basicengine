/* ============================================================================
 * Basicengine - audio: 3D spatialization (attenuation + stereo pan)
 * ----------------------------------------------------------------------------
 * Rule 1: no OS headers.
 * ========================================================================== */

#include "be/audio/spatial.hpp"

#include <cmath>

namespace be {
namespace audio {

namespace {

inline float clamp01(float v) {
    return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v);
}

} // namespace

SpatialOutput computeSpatial(const Listener& listener,
                             const SpatialSource& source) {
    SpatialOutput out;

    // Distance attenuation (inverse-clamped model).
    const math::Vec3 toSource = source.position - listener.position;
    const float distSq = math::lengthSquared(toSource);
    const float dist   = std::sqrt(distSq);

    if (dist <= source.minDistance) {
        out.gain = 1.0f;
    } else if (dist >= source.maxDistance) {
        out.gain = 0.0f;
    } else {
        const float denom = source.minDistance +
                            source.rolloff * (dist - source.minDistance);
        out.gain = (denom > 1.0e-6f) ? (source.minDistance / denom) : 0.0f;
        out.gain = clamp01(out.gain);
    }

    // Panning: project source direction onto the listener's right axis.
    float pan = 0.0f;
    if (distSq > 1.0e-8f) {
        const math::Vec3 fwd   = math::normalize(listener.forward);
        const math::Vec3 up    = math::normalize(listener.up);
        const math::Vec3 right = math::normalize(math::cross(fwd, up));
        if (math::lengthSquared(right) > 1.0e-8f) {
            const math::Vec3 dir = toSource / dist;
            pan = math::dot(dir, right);
            // Clamp to [-1, 1] to guard against tiny numerical overshoot.
            if (pan < -1.0f) pan = -1.0f;
            if (pan >  1.0f) pan =  1.0f;
        }
    }

    // Equal-power pan law: angle in [0, PI/2].
    const float angle = (pan + 1.0f) * (math::PI * 0.25f);
    out.panLeft  = std::cos(angle);
    out.panRight = std::sin(angle);

    // Below minDistance / at listener position, the pan is centred.
    if (distSq <= 1.0e-8f) {
        out.panLeft  = 0.70710678f;
        out.panRight = 0.70710678f;
    }

    return out;
}

SpatialOutput computeSpatial(const Listener& listener,
                             const math::Vec3& sourcePosition,
                             float minDistance,
                             float maxDistance,
                             float rolloff) {
    SpatialSource s;
    s.position    = sourcePosition;
    s.minDistance = minDistance;
    s.maxDistance = maxDistance;
    s.rolloff     = rolloff;
    return computeSpatial(listener, s);
}

} // namespace audio
} // namespace be
