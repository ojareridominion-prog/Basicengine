#ifndef BE_PHYSICS_TYPES_HPP
#define BE_PHYSICS_TYPES_HPP

/* ============================================================================
 * Basicengine - physics: shared types
 * ----------------------------------------------------------------------------
 * Pure C++17, zero OS / JNI / Win32 / Cocoa / Metal / ObjC headers (Rule 1).
 * All physics modules depend only on this header and be/math/types.hpp.
 * ========================================================================== */

#include "be/math/types.hpp"
#include "platform/export.h"

#include <cstdint>

namespace be {
namespace physics {

using math::Vec3;
using math::Quat;

// Body handle. Indices are stable for the lifetime of a PhysicsWorld; callers
// must not use a BodyId after destroyBody().
using BodyId = uint32_t;
constexpr BodyId BE_INVALID_BODY_ID = 0xFFFFFFFFu;

// ----------------------------------------------------------------------------
// Shapes
// ----------------------------------------------------------------------------
enum class ShapeType : uint32_t {
    Sphere  = 0,
    Box     = 1,
    Capsule = 2
};

struct Shape {
    ShapeType  type       = ShapeType::Sphere;
    math::Vec3 halfExtents{ 0.5f, 0.5f, 0.5f };  // Box
    float      radius     = 0.5f;                 // Sphere / Capsule
    float      halfHeight = 0.5f;                 // Capsule (Y-axis cylinder half-length)

    static Shape sphere(float r) {
        Shape s; s.type = ShapeType::Sphere; s.radius = r; return s;
    }
    static Shape box(const math::Vec3& he) {
        Shape s; s.type = ShapeType::Box; s.halfExtents = he; return s;
    }
    static Shape capsule(float r, float halfH) {
        Shape s; s.type = ShapeType::Capsule;
        s.radius = r; s.halfHeight = halfH;
        return s;
    }
};

// ----------------------------------------------------------------------------
// Axis-aligned bounding box
// ----------------------------------------------------------------------------
struct AABB {
    math::Vec3 min{ -0.5f, -0.5f, -0.5f };
    math::Vec3 max{  0.5f,  0.5f,  0.5f };

    bool overlaps(const AABB& o) const {
        return min.x <= o.max.x && max.x >= o.min.x
            && min.y <= o.max.y && max.y >= o.min.y
            && min.z <= o.max.z && max.z >= o.min.z;
    }

    math::Vec3 center() const { return (min + max) * 0.5f; }
    math::Vec3 extent() const { return (max - min) * 0.5f; }
};

/* Compute the world-space AABB for a shape at the given transform.
 * Implemented in collision.cpp. */
BE_API AABB computeAABB(const math::Vec3& position,
                        const math::Quat& orientation,
                        const Shape& shape);

} // namespace physics
} // namespace be

#endif // BE_PHYSICS_TYPES_HPP
