#ifndef BE_PHYSICS_DYNAMICS_HPP
#define BE_PHYSICS_DYNAMICS_HPP

/* ============================================================================
 * Basicengine - physics: rigid bodies + world stepping
 * ----------------------------------------------------------------------------
 * PhysicsWorld owns bodies, runs the fixed-timestep loop, drives broadphase +
 * narrowphase + solver, and exposes force/impulse entry points.
 *
 * Stepping order (semi-implicit Euler):
 *   1. Integrate velocities (gravity + accumulated forces, damping)
 *   2. Broadphase + narrowphase (contacts from current positions)
 *   3. Wake sleeping bodies touched by awake bodies
 *   4. Sequential-impulse velocity solve (Baumgarte + friction + restitution)
 *   5. Integrate positions using solved velocities
 *   6. Update sleep state; clear force accumulators
 * ========================================================================== */

#include "be/physics/physics_types.hpp"
#include "be/physics/collision.hpp"
#include "be/physics/solver.hpp"
#include "be/physics/broadphase.hpp"

#include <cstdint>
#include <vector>

namespace be {
namespace physics {

// ----------------------------------------------------------------------------
// RigidBody
// ----------------------------------------------------------------------------
struct RigidBody {
    // Transform
    math::Vec3 position{ 0.0f, 0.0f, 0.0f };
    math::Quat orientation = math::Quat::identity();

    // Velocities
    math::Vec3 linearVelocity{ 0.0f, 0.0f, 0.0f };
    math::Vec3 angularVelocity{ 0.0f, 0.0f, 0.0f };

    // Accumulators (cleared each fixed step)
    math::Vec3 forceAccum{ 0.0f, 0.0f, 0.0f };
    math::Vec3 torqueAccum{ 0.0f, 0.0f, 0.0f };

    // Mass properties. invMass == 0 means static / infinite mass.
    float      invMass = 1.0f;
    math::Vec3 invInertiaLocal{ 1.0f, 1.0f, 1.0f };

    // Material
    float restitution    = 0.2f;
    float friction       = 0.5f;
    float linearDamping  = 0.01f;
    float angularDamping = 0.01f;

    // Shape
    Shape shape;

    // Flags
    bool isStatic   = false;
    bool isSleeping = false;
    bool isParticle = false;   // skip rotation / torque

    // Sleep bookkeeping
    float sleepTimer = 0.0f;
};

struct BodyDesc {
    Shape      shape;
    math::Vec3 position{ 0.0f, 0.0f, 0.0f };
    math::Quat orientation = math::Quat::identity();
    math::Vec3 linearVelocity{ 0.0f, 0.0f, 0.0f };
    math::Vec3 angularVelocity{ 0.0f, 0.0f, 0.0f };
    float      mass           = 1.0f;   // 0 => static
    float      restitution    = 0.2f;
    float      friction       = 0.5f;
    float      linearDamping  = 0.01f;
    float      angularDamping = 0.01f;
    bool       isStatic       = false;
    bool       isSleeping     = false;
    bool       isParticle     = false;
};

// ----------------------------------------------------------------------------
// PhysicsWorld
// ----------------------------------------------------------------------------
class BE_API PhysicsWorld {
public:
    PhysicsWorld();
    ~PhysicsWorld() = default;

    PhysicsWorld(const PhysicsWorld&) = delete;
    PhysicsWorld& operator=(const PhysicsWorld&) = delete;

    // ---- Body management ----
    BodyId createBody(const BodyDesc& desc);
    void   destroyBody(BodyId id);
    void   clear();

    RigidBody*       getBody(BodyId id);
    const RigidBody* getBody(BodyId id) const;
    size_t           bodyCount() const;

    // ---- Forces / impulses ----
    void applyForce(BodyId id, const math::Vec3& force);
    void applyForceAtPoint(BodyId id, const math::Vec3& force, const math::Vec3& worldPoint);
    void applyTorque(BodyId id, const math::Vec3& torque);
    void applyImpulse(BodyId id, const math::Vec3& impulse);
    void applyImpulseAtPoint(BodyId id, const math::Vec3& impulse, const math::Vec3& worldPoint);

    // ---- Settings ----
    void setGravity(const math::Vec3& g)         { m_gravity = g; }
    math::Vec3 gravity() const                   { return m_gravity; }

    void setFixedTimestep(float dt)              { m_fixedDt = dt; }
    float fixedTimestep() const                  { return m_fixedDt; }

    void setSolverConfig(const SolverConfig& c)  { m_config = c; }
    const SolverConfig& solverConfig() const     { return m_config; }

    void setSleepingEnabled(bool enabled)        { m_sleepingEnabled = enabled; }
    bool sleepingEnabled() const                 { return m_sleepingEnabled; }

    void setSleepLinearThreshold(float v)        { m_sleepLinearThreshold = v; }
    void setSleepAngularThreshold(float v)       { m_sleepAngularThreshold = v; }
    void setSleepTimeThreshold(float v)          { m_sleepTimeThreshold = v; }

    // ---- Stepping ----
    /* Advance simulation by dt seconds using the internal fixed-timestep
     * accumulator. Returns the number of fixed steps taken. */
    int  step(float dt);

    /* Perform exactly one fixed step (ignores accumulator). */
    void stepFixed();

    // ---- Raycast ----
    RaycastHit raycast(const math::Vec3& origin, const math::Vec3& direction,
                       float maxDistance = 1.0e9f) const;

private:
    struct BodySlot {
        RigidBody body;
        bool      alive = false;
    };

    RigidBody makeBody(const BodyDesc& desc) const;

    void integrateVelocities(float dt);
    void integratePositions(float dt);
    void updateSleep(float dt);
    void clearForces();

    // Append-only slot storage. BodyId == slot index; destroyed slots stay
    // dead and are skipped by every iteration. Deterministic iteration order.
    std::vector<BodySlot> m_slots;

    // Simulation parameters
    math::Vec3    m_gravity{ 0.0f, -9.81f, 0.0f };
    float         m_fixedDt = 1.0f / 60.0f;
    float         m_accumulator = 0.0f;
    SolverConfig  m_config;
    bool          m_sleepingEnabled = true;
    float         m_sleepLinearThreshold  = 0.01f;
    float         m_sleepAngularThreshold = 0.02f;
    float         m_sleepTimeThreshold    = 0.5f;

    // Reusable step buffers
    BroadphaseSweep                m_broadphase;
    std::vector<BroadphasePair>    m_pairs;         // broadphase output
    std::vector<uint32_t>          m_contactPairA;  // parallel to m_manifolds
    std::vector<uint32_t>          m_contactPairB;
    std::vector<ContactManifold>   m_manifolds;
    std::vector<SolverBody>        m_solverBodies;  // indexed by slot
};

} // namespace physics
} // namespace be

#endif // BE_PHYSICS_DYNAMICS_HPP
