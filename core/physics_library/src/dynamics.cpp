/* ============================================================================
 * Basicengine - physics: PhysicsWorld implementation
 * ----------------------------------------------------------------------------
 * Rule 1: no OS headers. Deterministic fixed-dt stepping with sleeping/static
 * body support (invMass == 0).
 * ========================================================================== */

#include "be/physics/dynamics.hpp"

#include <algorithm>
#include <cmath>

namespace be {
namespace physics {

namespace {

// Compute the world-space inverse inertia 3x3 (row-major) from a local
// diagonal inverse inertia and an orientation quaternion.
void computeInvInertiaWorld(const math::Quat& q,
                            const math::Vec3& invILocal,
                            float out[9]) {
    const float xx = q.x * q.x, yy = q.y * q.y, zz = q.z * q.z;
    const float xy = q.x * q.y, xz = q.x * q.z, yz = q.y * q.z;
    const float wx = q.w * q.x, wy = q.w * q.y, wz = q.w * q.z;

    // Rotation matrix R (row-major 3x3).
    const float R[9] = {
        1.0f - 2.0f * (yy + zz),  2.0f * (xy - wz),          2.0f * (xz + wy),
        2.0f * (xy + wz),         1.0f - 2.0f * (xx + zz),    2.0f * (yz - wx),
        2.0f * (xz - wy),         2.0f * (yz + wx),          1.0f - 2.0f * (xx + yy)
    };

    // invI_world = R * diag(invILocal) * R^T
    // [i][j] = sum_k R[i][k] * invILocal[k] * R[j][k]
    for (int i = 0; i < 3; ++i) {
        for (int j = 0; j < 3; ++j) {
            float sum = 0.0f;
            sum += R[i * 3 + 0] * invILocal.x * R[j * 3 + 0];
            sum += R[i * 3 + 1] * invILocal.y * R[j * 3 + 1];
            sum += R[i * 3 + 2] * invILocal.z * R[j * 3 + 2];
            out[i * 3 + j] = sum;
        }
    }
}

} // namespace

// ============================================================================
// Construction / body management
// ============================================================================
PhysicsWorld::PhysicsWorld() = default;

RigidBody PhysicsWorld::makeBody(const BodyDesc& desc) const {
    RigidBody b;
    b.position       = desc.position;
    b.orientation    = desc.orientation;
    b.linearVelocity = desc.linearVelocity;
    b.angularVelocity = desc.angularVelocity;

    b.shape = desc.shape;

    b.restitution    = desc.restitution;
    b.friction       = desc.friction;
    b.linearDamping  = desc.linearDamping;
    b.angularDamping = desc.angularDamping;

    b.isStatic   = desc.isStatic || desc.mass <= 0.0f;
    b.isParticle = desc.isParticle;
    b.isSleeping = desc.isSleeping;

    if (b.isStatic) {
        b.invMass = 0.0f;
        b.invInertiaLocal = { 0.0f, 0.0f, 0.0f };
        b.linearVelocity  = { 0.0f, 0.0f, 0.0f };
        b.angularVelocity = { 0.0f, 0.0f, 0.0f };
    } else {
        b.invMass = 1.0f / desc.mass;
        // Approximate inertia for unit-ish shapes. Real games supply shape-
        // specific inertia; here we derive reasonable defaults from the
        // bounding volume.
        math::Vec3 invI;
        switch (desc.shape.type) {
            case ShapeType::Sphere: {
                const float r = desc.shape.radius;
                const float I = 0.4f * desc.mass * r * r;  // solid sphere: 2/5 m r²
                const float inv = (I > 1.0e-8f) ? (1.0f / I) : 0.0f;
                invI = { inv, inv, inv };
                break;
            }
            case ShapeType::Box: {
                const float m = desc.mass;
                const float x = desc.shape.halfExtents.x;
                const float y = desc.shape.halfExtents.y;
                const float z = desc.shape.halfExtents.z;
                // Solid box: Ix = 1/3 m (y² + z²), etc. (mass and half-extents)
                const float Ix = (1.0f / 3.0f) * m * (y * y + z * z);
                const float Iy = (1.0f / 3.0f) * m * (x * x + z * z);
                const float Iz = (1.0f / 3.0f) * m * (x * x + y * y);
                invI = {
                    Ix > 1.0e-8f ? 1.0f / Ix : 0.0f,
                    Iy > 1.0e-8f ? 1.0f / Iy : 0.0f,
                    Iz > 1.0e-8f ? 1.0f / Iz : 0.0f
                };
                break;
            }
            case ShapeType::Capsule: {
                // Approximate as a cylinder of the same radius and total height.
                const float r = desc.shape.radius;
                const float h = 2.0f * (desc.shape.halfHeight + desc.shape.radius);
                const float m = desc.mass;
                const float Iy = 0.5f * m * r * r;                       // about Y
                const float Ix = (1.0f / 12.0f) * m * (3.0f * r * r + h * h);
                invI = {
                    Ix > 1.0e-8f ? 1.0f / Ix : 0.0f,
                    Iy > 1.0e-8f ? 1.0f / Iy : 0.0f,
                    Ix > 1.0e-8f ? 1.0f / Ix : 0.0f
                };
                break;
            }
        }
        b.invInertiaLocal = b.isParticle
            ? math::Vec3{ 0.0f, 0.0f, 0.0f }
            : invI;
    }

    return b;
}

BodyId PhysicsWorld::createBody(const BodyDesc& desc) {
    // Reuse a dead slot if one exists, so m_slots does not grow unboundedly
    // across spawn/despawn cycles. BodyId remains a slot index.
    BodyId id = BE_INVALID_BODY_ID;
    for (size_t i = 0; i < m_slots.size(); ++i) {
        if (!m_slots[i].alive) {
            id = static_cast<BodyId>(i);
            break;
        }
    }

    if (id == BE_INVALID_BODY_ID) {
        id = static_cast<BodyId>(m_slots.size());
        BodySlot slot;
        slot.body  = makeBody(desc);
        slot.alive = true;
        m_slots.push_back(slot);
    } else {
        m_slots[id].body  = makeBody(desc);
        m_slots[id].alive = true;
    }
    return id;
}

void PhysicsWorld::destroyBody(BodyId id) {
    if (id >= m_slots.size()) return;
    m_slots[id].alive = false;
}

void PhysicsWorld::clear() {
    m_slots.clear();
    m_pairs.clear();
    m_contactPairA.clear();
    m_contactPairB.clear();
    m_manifolds.clear();
    m_solverBodies.clear();
    m_broadphase.clear();
    m_accumulator = 0.0f;
}

RigidBody* PhysicsWorld::getBody(BodyId id) {
    if (id >= m_slots.size() || !m_slots[id].alive) return nullptr;
    return &m_slots[id].body;
}

const RigidBody* PhysicsWorld::getBody(BodyId id) const {
    if (id >= m_slots.size() || !m_slots[id].alive) return nullptr;
    return &m_slots[id].body;
}

size_t PhysicsWorld::bodyCount() const {
    size_t n = 0;
    for (const BodySlot& s : m_slots) if (s.alive) ++n;
    return n;
}

// ============================================================================
// Forces / impulses
// ============================================================================
void PhysicsWorld::applyForce(BodyId id, const math::Vec3& force) {
    RigidBody* b = getBody(id);
    if (!b || b->isStatic) return;
    b->forceAccum += force;
    b->isSleeping = false;
    b->sleepTimer = 0.0f;
}

void PhysicsWorld::applyForceAtPoint(BodyId id, const math::Vec3& force,
                                     const math::Vec3& worldPoint) {
    RigidBody* b = getBody(id);
    if (!b || b->isStatic) return;
    b->forceAccum += force;
    const math::Vec3 r = worldPoint - b->position;
    b->torqueAccum += math::cross(r, force);
    b->isSleeping = false;
    b->sleepTimer = 0.0f;
}

void PhysicsWorld::applyTorque(BodyId id, const math::Vec3& torque) {
    RigidBody* b = getBody(id);
    if (!b || b->isStatic || b->isParticle) return;
    b->torqueAccum += torque;
    b->isSleeping = false;
    b->sleepTimer = 0.0f;
}

void PhysicsWorld::applyImpulse(BodyId id, const math::Vec3& impulse) {
    RigidBody* b = getBody(id);
    if (!b || b->isStatic) return;
    b->linearVelocity += impulse * b->invMass;
    b->isSleeping = false;
    b->sleepTimer = 0.0f;
}

void PhysicsWorld::applyImpulseAtPoint(BodyId id, const math::Vec3& impulse,
                                       const math::Vec3& worldPoint) {
    RigidBody* b = getBody(id);
    if (!b || b->isStatic) return;
    b->linearVelocity += impulse * b->invMass;
    if (!b->isParticle) {
        const math::Vec3 r = worldPoint - b->position;
        const math::Vec3 angularImpulse = math::cross(r, impulse);
        // ω += invI_world * angularImpulse
        float invIWorld[9];
        computeInvInertiaWorld(b->orientation, b->invInertiaLocal, invIWorld);
        b->angularVelocity += {
            invIWorld[0] * angularImpulse.x + invIWorld[1] * angularImpulse.y + invIWorld[2] * angularImpulse.z,
            invIWorld[3] * angularImpulse.x + invIWorld[4] * angularImpulse.y + invIWorld[5] * angularImpulse.z,
            invIWorld[6] * angularImpulse.x + invIWorld[7] * angularImpulse.y + invIWorld[8] * angularImpulse.z
        };
    }
    b->isSleeping = false;
    b->sleepTimer = 0.0f;
}

// ============================================================================
// Integration
// ============================================================================
void PhysicsWorld::integrateVelocities(float dt) {
    for (BodySlot& slot : m_slots) {
        if (!slot.alive) continue;
        RigidBody& b = slot.body;
        if (b.isStatic || b.isSleeping) continue;

        // Gravity as acceleration (mass-independent).
        b.linearVelocity += m_gravity * dt;

        // Accumulated forces (divided by mass via invMass).
        b.linearVelocity += b.forceAccum * (b.invMass * dt);

        // Angular acceleration from torque.
        if (!b.isParticle) {
            float invIWorld[9];
            computeInvInertiaWorld(b.orientation, b.invInertiaLocal, invIWorld);
            const math::Vec3 alpha = {
                invIWorld[0] * b.torqueAccum.x + invIWorld[1] * b.torqueAccum.y + invIWorld[2] * b.torqueAccum.z,
                invIWorld[3] * b.torqueAccum.x + invIWorld[4] * b.torqueAccum.y + invIWorld[5] * b.torqueAccum.z,
                invIWorld[6] * b.torqueAccum.x + invIWorld[7] * b.torqueAccum.y + invIWorld[8] * b.torqueAccum.z
            };
            b.angularVelocity += alpha * dt;
        }

        // Linear / angular damping (simple exponential decay).
        const float linDamp = 1.0f - b.linearDamping * dt;
        const float angDamp = 1.0f - b.angularDamping * dt;
        b.linearVelocity  *= (linDamp < 0.0f) ? 0.0f : linDamp;
        b.angularVelocity *= (angDamp < 0.0f) ? 0.0f : angDamp;
    }
}

void PhysicsWorld::integratePositions(float dt) {
    for (BodySlot& slot : m_slots) {
        if (!slot.alive) continue;
        RigidBody& b = slot.body;
        if (b.isStatic || b.isSleeping) continue;

        b.position += b.linearVelocity * dt;

        if (!b.isParticle) {
            // Semi-implicit orientation update: q' = q + 0.5 * ω_world * q * dt
            // where ω_world is the angular velocity quaternion.
            const math::Quat omegaQ{ b.angularVelocity.x, b.angularVelocity.y,
                                     b.angularVelocity.z, 0.0f };
            const math::Quat dq = omegaQ * b.orientation * 0.5f;
            b.orientation = math::normalize(b.orientation + dq * dt);
        }
    }
}

void PhysicsWorld::updateSleep(float dt) {
    if (!m_sleepingEnabled) return;

    const float linSq = m_sleepLinearThreshold  * m_sleepLinearThreshold;
    const float angSq = m_sleepAngularThreshold * m_sleepAngularThreshold;

    for (BodySlot& slot : m_slots) {
        if (!slot.alive) continue;
        RigidBody& b = slot.body;
        if (b.isStatic || b.isSleeping) continue;

        const float vSq = math::lengthSquared(b.linearVelocity);
        const float wSq = math::lengthSquared(b.angularVelocity);

        if (vSq < linSq && wSq < angSq) {
            b.sleepTimer += dt;
            if (b.sleepTimer >= m_sleepTimeThreshold) {
                b.isSleeping = true;
                b.linearVelocity  = { 0.0f, 0.0f, 0.0f };
                b.angularVelocity = { 0.0f, 0.0f, 0.0f };
            }
        } else {
            b.sleepTimer = 0.0f;
        }
    }
}

void PhysicsWorld::clearForces() {
    for (BodySlot& slot : m_slots) {
        if (!slot.alive) continue;
        slot.body.forceAccum  = { 0.0f, 0.0f, 0.0f };
        slot.body.torqueAccum = { 0.0f, 0.0f, 0.0f };
    }
}

// ============================================================================
// Fixed step
// ============================================================================
void PhysicsWorld::stepFixed() {
    const float dt = m_fixedDt;

    // 1. Integrate velocities (gravity + forces + damping).
    integrateVelocities(dt);

    // 2. Broadphase.
    m_broadphase.clear();
    for (uint32_t i = 0; i < static_cast<uint32_t>(m_slots.size()); ++i) {
        if (!m_slots[i].alive) continue;
        const RigidBody& b = m_slots[i].body;
        const AABB box = computeAABB(b.position, b.orientation, b.shape);
        m_broadphase.insert(i, box);
    }
    m_broadphase.computePairs(m_pairs);

    // 3. Narrowphase + wake-up.
    m_manifolds.clear();
    m_contactPairA.clear();
    m_contactPairB.clear();

    for (const BroadphasePair& pair : m_pairs) {
        RigidBody& bodyA = m_slots[pair.a].body;
        RigidBody& bodyB = m_slots[pair.b].body;

        if (bodyA.isStatic && bodyB.isStatic) continue;
        if (bodyA.isSleeping && bodyB.isSleeping) continue;

        ContactManifold manifold;
        if (!collideShapes(bodyA.position, bodyA.orientation, bodyA.shape,
                           bodyB.position, bodyB.orientation, bodyB.shape, manifold)) {
            continue;
        }

        // Wake sleeping body if an awake non-static body touches it.
        if (bodyA.isSleeping && !bodyB.isSleeping && !bodyB.isStatic) {
            bodyA.isSleeping = false;
            bodyA.sleepTimer = 0.0f;
        }
        if (bodyB.isSleeping && !bodyA.isSleeping && !bodyA.isStatic) {
            bodyB.isSleeping = false;
            bodyB.sleepTimer = 0.0f;
        }

        m_contactPairA.push_back(pair.a);
        m_contactPairB.push_back(pair.b);
        m_manifolds.push_back(manifold);
    }

    // 4. Pre-solve: snapshot active bodies into SolverBody and record
    //    pre-solve relative normal velocities (for restitution).
    //
    //    Sleeping bodies are treated as static (invMass = 0, invI = 0) in
    //    the solver so their awake neighbors react as if resting on a fixed
    //    surface. The write-back step skips sleeping bodies, so any solver
    //    impulses applied to them would otherwise be lost while still
    //    "splitting" the impulse away from the awake partner.
    m_solverBodies.resize(m_slots.size());
    for (size_t i = 0; i < m_slots.size(); ++i) {
        SolverBody sb{};
        if (!m_slots[i].alive) {
            m_solverBodies[i] = sb;
            continue;
        }
        RigidBody& b = m_slots[i].body;
        if (b.isStatic || b.isSleeping) {
            sb.invMass = 0.0f;
            // invInertiaWorld is zero-initialized by SolverBody{}; leave zero.
        } else {
            sb.invMass = b.invMass;
            computeInvInertiaWorld(b.orientation, b.invInertiaLocal,
                                   sb.invInertiaWorld);
        }
        sb.linearVelocity  = b.linearVelocity;
        sb.angularVelocity = b.angularVelocity;
        sb.restitution     = b.restitution;
        sb.friction        = b.friction;
        sb.isParticle      = b.isParticle;
        m_solverBodies[i] = sb;
    }

    for (size_t k = 0; k < m_manifolds.size(); ++k) {
        ContactManifold& m = m_manifolds[k];
        const RigidBody& bA = m_slots[m_contactPairA[k]].body;
        const RigidBody& bB = m_slots[m_contactPairB[k]].body;
        for (int p = 0; p < m.pointCount; ++p) {
            ContactPoint& cp = m.points[p];
            const math::Vec3 vA = bA.linearVelocity + math::cross(bA.angularVelocity, cp.rA);
            const math::Vec3 vB = bB.linearVelocity + math::cross(bB.angularVelocity, cp.rB);
            cp.vn_initial = math::dot(vB - vA, cp.normal);
            cp.normalImpulse = 0.0f;
            cp.tangentImpulse[0] = 0.0f;
            cp.tangentImpulse[1] = 0.0f;
        }
    }

    // 5. Velocity solve (sequential impulses).
    for (int iter = 0; iter < m_config.velocityIterations; ++iter) {
        for (size_t k = 0; k < m_manifolds.size(); ++k) {
            const uint32_t a = m_contactPairA[k];
            const uint32_t b = m_contactPairB[k];
            solveContact(m_solverBodies[a], m_solverBodies[b],
                         m_manifolds[k], m_config, dt);
        }
    }

    // 6. Write solved velocities back. Sleeping bodies are skipped — their
    //    velocities must not be churned by the solver.
    for (size_t i = 0; i < m_slots.size(); ++i) {
        if (!m_slots[i].alive) continue;
        RigidBody& b = m_slots[i].body;
        if (b.isStatic || b.isSleeping) continue;
        b.linearVelocity  = m_solverBodies[i].linearVelocity;
        b.angularVelocity = m_solverBodies[i].angularVelocity;
    }

    // 7. Integrate positions.
    integratePositions(dt);

    // 8. Sleep update.
    updateSleep(dt);

    // 9. Clear per-step force accumulators.
    clearForces();
}

int PhysicsWorld::step(float dt) {
    if (dt <= 0.0f || m_fixedDt <= 0.0f) return 0;

    // Clamp accumulator and per-call step count to avoid spiral-of-death on
    // long hitches (e.g. a multi-second first frame).
    constexpr int   MAX_STEPS_PER_CALL = 8;
    constexpr float MAX_ACCUMULATOR    = 8.0f * (1.0f / 60.0f);  // ≈ 0.133 s

    m_accumulator += dt;
    if (m_accumulator > MAX_ACCUMULATOR) m_accumulator = MAX_ACCUMULATOR;

    int steps = 0;
    while (m_accumulator >= m_fixedDt && steps < MAX_STEPS_PER_CALL) {
        stepFixed();
        m_accumulator -= m_fixedDt;
        ++steps;
    }
    return steps;
}

// ============================================================================
// Raycast (against all bodies)
// ============================================================================
RaycastHit PhysicsWorld::raycast(const math::Vec3& origin,
                                 const math::Vec3& direction,
                                 float maxDistance) const {
    RaycastHit best;
    best.hit = false;
    best.t   = maxDistance;

    const math::Vec3 dir = math::normalize(direction);
    if (math::lengthSquared(dir) < 1.0e-12f) return best;

    for (const BodySlot& slot : m_slots) {
        if (!slot.alive) continue;
        const RigidBody& b = slot.body;
        const RaycastHit h = raycastShape(origin, dir, b.position, b.orientation,
                                          b.shape, best.t);
        if (h.hit && h.t < best.t) {
            best = h;
        }
    }
    return best;
}

} // namespace physics
} // namespace be
