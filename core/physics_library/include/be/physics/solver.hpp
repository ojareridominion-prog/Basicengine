#ifndef BE_PHYSICS_SOLVER_HPP
#define BE_PHYSICS_SOLVER_HPP

/* ============================================================================
 * Basicengine - physics: sequential-impulse constraint solver
 * ----------------------------------------------------------------------------
 * Works on SolverBody snapshots: the world builds one per active body before
 * the velocity solve and writes the resulting velocities back afterwards.
 *
 * Contact constraints use a Baumgarte velocity bias for penetration recovery,
 * Coulomb friction (two tangent directions, each clamped independently), and
 * restitution above a velocity threshold. This is the standard "sequential
 * impulse" scheme.
 * ========================================================================== */

#include "be/physics/physics_types.hpp"
#include "be/physics/collision.hpp"

namespace be {
namespace physics {

// Per-body state consumed/produced by the solver.
struct SolverBody {
    math::Vec3 linearVelocity;
    math::Vec3 angularVelocity;

    float      invMass   = 1.0f;     // 0 = static / infinite mass
    float      invInertiaWorld[9] = { 0,0,0, 0,0,0, 0,0,0 };  // row-major 3x3

    float      restitution = 0.2f;
    float      friction    = 0.5f;
    bool       isParticle  = false;   // skip angular terms
};

struct SolverConfig {
    int   velocityIterations     = 8;
    int   positionIterations     = 3;      // reserved (Baumgarte does the work)
    float baumgarteFactor        = 0.2f;
    float penetrationSlop        = 0.005f;
    float restitutionThreshold   = 1.0f;
    float frictionCoefficient    = 0.5f;
};

/* Resolve one contact manifold between two bodies. Writes updated velocities
 * back into bodyA and bodyB. Idempotent w.r.t. the manifold's accumulated
 * impulse fields - callers iterate this function to convergence. */
BE_API void solveContact(SolverBody& bodyA, SolverBody& bodyB,
                         ContactManifold& manifold,
                         const SolverConfig& config,
                         float dt);

} // namespace physics
} // namespace be

#endif // BE_PHYSICS_SOLVER_HPP
