#ifndef BE_PHYSICS_COLLISION_HPP
#define BE_PHYSICS_COLLISION_HPP

/* ============================================================================
 * Basicengine - physics: narrowphase collision detection + raycasts
 * ----------------------------------------------------------------------------
 * Produces contact manifolds (up to 4 points) with a contact normal that
 * points FROM body A TOWARD body B in world space. Penetration is always
 * non-negative.
 *
 * Heavy operations are declared here and implemented in collision.cpp.
 * ========================================================================== */

#include "be/physics/physics_types.hpp"

namespace be {
namespace physics {

// ----------------------------------------------------------------------------
// Contact data
// ----------------------------------------------------------------------------
struct ContactPoint {
    math::Vec3 position;              // world-space contact point (midpoint of overlap)
    math::Vec3 normal;                // unit vector, from A toward B
    float      penetration = 0.0f;    // positive when overlapping
    math::Vec3 rA;                    // position - bodyA.position
    math::Vec3 rB;                    // position - bodyB.position

    // Solver scratch (filled by the world before the velocity solve).
    float vn_initial = 0.0f;          // relative normal velocity before solve
    float normalImpulse = 0.0f;       // accumulated normal impulse
    float tangentImpulse[2] = { 0.0f, 0.0f };  // accumulated tangent impulses
};

struct ContactManifold {
    int          pointCount = 0;
    ContactPoint points[4];
};

// ----------------------------------------------------------------------------
// Narrowphase
// ----------------------------------------------------------------------------
/* Dispatch on shape types. Returns true when overlapping. */
BE_API bool collideShapes(const math::Vec3& posA, const math::Quat& rotA, const Shape& shapeA,
                          const math::Vec3& posB, const math::Quat& rotB, const Shape& shapeB,
                          ContactManifold& outManifold);

/* Individual primitives. All conventions match: normal points from A to B,
 * penetration is positive when overlapping. */
BE_API bool collideSphereSphere(const math::Vec3& posA, float rA,
                                const math::Vec3& posB, float rB,
                                ContactManifold& out);

BE_API bool collideSphereBox(const math::Vec3& spherePos, float sphereRadius,
                             const math::Vec3& boxPos, const math::Quat& boxRot,
                             const math::Vec3& boxHalfExtents,
                             ContactManifold& out);

BE_API bool collideSphereCapsule(const math::Vec3& spherePos, float sphereRadius,
                                 const math::Vec3& capPos, const math::Quat& capRot,
                                 float capRadius, float capHalfHeight,
                                 ContactManifold& out);

BE_API bool collideBoxBox(const math::Vec3& posA, const math::Quat& rotA,
                          const math::Vec3& halfA,
                          const math::Vec3& posB, const math::Quat& rotB,
                          const math::Vec3& halfB,
                          ContactManifold& out);

BE_API bool collideBoxCapsule(const math::Vec3& boxPos, const math::Quat& boxRot,
                              const math::Vec3& boxHalf,
                              const math::Vec3& capPos, const math::Quat& capRot,
                              float capRadius, float capHalfHeight,
                              ContactManifold& out);

BE_API bool collideCapsuleCapsule(const math::Vec3& pA, const math::Quat& rotA,
                                  float rA, float halfA,
                                  const math::Vec3& pB, const math::Quat& rotB,
                                  float rB, float halfB,
                                  ContactManifold& out);

// ----------------------------------------------------------------------------
// Raycasts
// ----------------------------------------------------------------------------
struct RaycastHit {
    bool       hit = false;
    float      t = 0.0f;
    math::Vec3 point;
    math::Vec3 normal;
};

BE_API RaycastHit raycastSphere(const math::Vec3& origin, const math::Vec3& dir,
                                const math::Vec3& center, float radius,
                                float maxDistance = 1.0e9f);

BE_API RaycastHit raycastAABB(const math::Vec3& origin, const math::Vec3& dir,
                              const AABB& box, float maxDistance = 1.0e9f);

BE_API RaycastHit raycastBox(const math::Vec3& origin, const math::Vec3& dir,
                             const math::Vec3& boxPos, const math::Quat& boxRot,
                             const math::Vec3& halfExtents,
                             float maxDistance = 1.0e9f);

BE_API RaycastHit raycastCapsule(const math::Vec3& origin, const math::Vec3& dir,
                                 const math::Vec3& capPos, const math::Quat& capRot,
                                 float radius, float halfHeight,
                                 float maxDistance = 1.0e9f);

/* Convenience dispatcher for a body's world transform + shape. */
BE_API RaycastHit raycastShape(const math::Vec3& origin, const math::Vec3& dir,
                               const math::Vec3& position, const math::Quat& orientation,
                               const Shape& shape, float maxDistance = 1.0e9f);

} // namespace physics
} // namespace be

#endif // BE_PHYSICS_COLLISION_HPP
