/* ============================================================================
 * Basicengine - physics: sequential-impulse constraint solver
 * ----------------------------------------------------------------------------
 * Rule 1: no OS headers.
 *
 * Per contact point:
 *   1. Compute normal effective mass K_n and relative normal velocity vn.
 *   2. Restitution target from vn_initial (stored before the solve), plus
 *      Baumgarte bias from penetration.
 *   3. Accumulate clamped normal impulse, apply it to both bodies.
 *   4. Compute two fixed tangent directions, accumulate clamped Coulomb
 *      friction (frictionPyramid = independent tangent clamps).
 *
 * The world pre-fills ContactPoint::vn_initial and calls solveContact() for
 * each (manifold, bodyA, bodyB) pair inside its iteration loop.
 * ========================================================================== */

#include "be/physics/solver.hpp"

#include <algorithm>
#include <cmath>

namespace be {
namespace physics {

namespace {

inline float clampf(float v, float lo, float hi) {
    return v < lo ? lo : (v > hi ? hi : v);
}

inline void tangentBasis(const math::Vec3& n, math::Vec3& t1, math::Vec3& t2) {
    math::Vec3 ref;
    if (std::fabs(n.x) > std::fabs(n.y) && std::fabs(n.x) > std::fabs(n.z)) {
        ref = math::Vec3{ 0.0f, 1.0f, 0.0f };
    } else if (std::fabs(n.y) > std::fabs(n.z)) {
        ref = math::Vec3{ 0.0f, 0.0f, 1.0f };
    } else {
        ref = math::Vec3{ 1.0f, 0.0f, 0.0f };
    }
    t1 = math::normalize(math::cross(n, ref));
    t2 = math::cross(n, t1);
}

// Apply the precomputed inverse world-space inertia (row-major 3x3).
inline math::Vec3 applyInvInertia(const SolverBody& b, const math::Vec3& v) {
    if (b.isParticle) return math::Vec3{ 0.0f, 0.0f, 0.0f };
    return {
        b.invInertiaWorld[0] * v.x + b.invInertiaWorld[1] * v.y + b.invInertiaWorld[2] * v.z,
        b.invInertiaWorld[3] * v.x + b.invInertiaWorld[4] * v.y + b.invInertiaWorld[5] * v.z,
        b.invInertiaWorld[6] * v.x + b.invInertiaWorld[7] * v.y + b.invInertiaWorld[8] * v.z
    };
}

} // namespace

void solveContact(SolverBody& bodyA, SolverBody& bodyB,
                  ContactManifold& manifold,
                  const SolverConfig& config,
                  float dt) {
    if (manifold.pointCount <= 0) return;
    if (bodyA.invMass == 0.0f && bodyB.invMass == 0.0f) return;

    const float invDt = (dt > 1.0e-8f) ? (1.0f / dt) : 0.0f;

    for (int p = 0; p < manifold.pointCount; ++p) {
        ContactPoint& cp = manifold.points[p];
        const math::Vec3& n  = cp.normal;
        const math::Vec3& rA = cp.rA;
        const math::Vec3& rB = cp.rB;

        // --- Normal effective mass K_n -------------------------------------
        const math::Vec3 rAxN = math::cross(rA, n);
        const math::Vec3 rBxN = math::cross(rB, n);
        const float kNormal =
            bodyA.invMass + bodyB.invMass +
            math::dot(applyInvInertia(bodyA, rAxN), rAxN) +
            math::dot(applyInvInertia(bodyB, rBxN), rBxN);
        if (kNormal < 1.0e-8f) continue;

        // --- Current relative normal velocity ------------------------------
        math::Vec3 vA = bodyA.linearVelocity + math::cross(bodyA.angularVelocity, rA);
        math::Vec3 vB = bodyB.linearVelocity + math::cross(bodyB.angularVelocity, rB);
        math::Vec3 relVel = vB - vA;
        const float vn = math::dot(relVel, n);

        // --- Target velocity (restitution + Baumgarte) ---------------------
        const float e = (bodyA.restitution + bodyB.restitution) * 0.5f;
        float target = 0.0f;
        if (cp.vn_initial < -config.restitutionThreshold) {
            target = -e * cp.vn_initial;  // positive
        }
        if (cp.penetration > config.penetrationSlop) {
            const float bias =
                config.baumgarteFactor *
                (cp.penetration - config.penetrationSlop) * invDt;
            if (bias > target) target = bias;
        }

        // --- Normal impulse (accumulated, clamped >= 0) --------------------
        float jn = (target - vn) / kNormal;
        float newAccum = cp.normalImpulse + jn;
        if (newAccum < 0.0f) newAccum = 0.0f;
        const float actualJn = newAccum - cp.normalImpulse;
        cp.normalImpulse = newAccum;

        if (actualJn != 0.0f) {
            const math::Vec3 impulseN = n * actualJn;
            bodyA.linearVelocity   -= impulseN * bodyA.invMass;
            bodyA.angularVelocity  -= applyInvInertia(bodyA, math::cross(rA, impulseN));
            bodyB.linearVelocity   += impulseN * bodyB.invMass;
            bodyB.angularVelocity  += applyInvInertia(bodyB, math::cross(rB, impulseN));
        }

        // --- Friction (two fixed tangents, independent Coulomb clamps) -----
        math::Vec3 t1, t2;
        tangentBasis(n, t1, t2);

        // Recompute relative velocity at contact after the normal impulse.
        vA = bodyA.linearVelocity + math::cross(bodyA.angularVelocity, rA);
        vB = bodyB.linearVelocity + math::cross(bodyB.angularVelocity, rB);
        relVel = vB - vA;

        const math::Vec3 tangents[2] = { t1, t2 };
        // Effective friction = combine(bodyA.friction, bodyB.friction), fall back to
        // config.frictionCoefficient when both are zero (older callers that don't set
        // per-body friction still get config behavior).
        float effFriction;
        const float sumF = bodyA.friction + bodyB.friction;
        if (sumF > 1.0e-6f) {
            effFriction = 0.5f * sumF;
        } else {
            effFriction = config.frictionCoefficient;
        }
        if (effFriction < 0.0f) effFriction = 0.0f;
        const float maxFriction = effFriction * std::fabs(cp.normalImpulse);

        for (int ti = 0; ti < 2; ++ti) {
            const math::Vec3& t = tangents[ti];
            const math::Vec3 rAxT = math::cross(rA, t);
            const math::Vec3 rBxT = math::cross(rB, t);
            const float kT =
                bodyA.invMass + bodyB.invMass +
                math::dot(applyInvInertia(bodyA, rAxT), rAxT) +
                math::dot(applyInvInertia(bodyB, rBxT), rBxT);
            if (kT < 1.0e-8f) continue;

            const float vt = math::dot(relVel, t);
            float jt = -vt / kT;
            float newAccumT = cp.tangentImpulse[ti] + jt;
            newAccumT = clampf(newAccumT, -maxFriction, maxFriction);
            const float actualJt = newAccumT - cp.tangentImpulse[ti];
            cp.tangentImpulse[ti] = newAccumT;

            if (actualJt != 0.0f) {
                const math::Vec3 impulseT = t * actualJt;
                bodyA.linearVelocity   -= impulseT * bodyA.invMass;
                bodyA.angularVelocity  -= applyInvInertia(bodyA, math::cross(rA, impulseT));
                bodyB.linearVelocity   += impulseT * bodyB.invMass;
                bodyB.angularVelocity  += applyInvInertia(bodyB, math::cross(rB, impulseT));
            }
        }
    }
}

} // namespace physics
} // namespace be
