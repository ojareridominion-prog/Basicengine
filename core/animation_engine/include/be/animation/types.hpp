#ifndef BE_ANIMATION_TYPES_HPP
#define BE_ANIMATION_TYPES_HPP

/* ============================================================================
 * Basicengine - animation: shared types
 * ----------------------------------------------------------------------------
 * Pure C++17, zero OS / JNI / Win32 / Cocoa / Metal / ObjC headers (Rule 1).
 * Only depends on be/math/types.hpp.
 *
 * Conventions
 * -----------
 * - Bones are stored parent-first: a bone's parent index is always less than
 *   its own index (roots use parent = -1).
 * - Bind pose is stored as a LOCAL transform per bone (translation/rotation/
 *   scale relative to parent). inverseBindMatrix is derived from the bind
 *   world transforms (see Skeleton::finalizeBindPose).
 * - "Pose" = a flat array indexed by bone index, holding local transforms.
 * ========================================================================== */

#include "be/math/types.hpp"
#include "platform/export.h"

#include <cstdint>
#include <string>
#include <vector>

namespace be {
namespace animation {

using math::Vec3;
using math::Quat;
using math::Mat4;

// ----------------------------------------------------------------------------
// BonePose: one bone's local transform.
// ----------------------------------------------------------------------------
struct BonePose {
    Vec3 translation{ 0.0f, 0.0f, 0.0f };
    Quat rotation{ 0.0f, 0.0f, 0.0f, 1.0f };   // identity
    Vec3 scale{ 1.0f, 1.0f, 1.0f };

    // Compose into a local matrix: T * R * S.
    inline Mat4 toMatrix() const {
        return Mat4::translation(translation)
             * quatToMat4(rotation)
             * Mat4::scale(scale);
    }
};

// ----------------------------------------------------------------------------
// Bone: skeleton entry.
// ----------------------------------------------------------------------------
struct Bone {
    std::string name;
    int         parent = -1;                        // -1 = root
    BonePose    bindPose;                           // local bind transform
    Mat4        inverseBindMatrix = Mat4::identity(); // filled by finalizeBindPose
};

// ----------------------------------------------------------------------------
// WrapMode: how time outside [0, duration) is mapped back into range.
// ----------------------------------------------------------------------------
enum class WrapMode : uint32_t {
    Clamp = 0,   // hold endpoint values
    Loop,        // modulo, wraps around
    PingPong     // reverse direction at endpoints
};

// ----------------------------------------------------------------------------
// Interpolation mode for keyframe tracks.
// ----------------------------------------------------------------------------
enum class Interpolation : uint32_t {
    Step = 0,    // hold previous key value
    Linear,      // linear (T/S) / slerp (R)
    Smooth       // smoothstep ease-in/out on the parameter, then same as Linear
};

} // namespace animation
} // namespace be

#endif // BE_ANIMATION_TYPES_HPP
