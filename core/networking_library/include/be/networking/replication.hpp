#ifndef BE_NETWORKING_REPLICATION_HPP
#define BE_NETWORKING_REPLICATION_HPP

/* ============================================================================
 * Basicengine - networking: state replication + RPCs
 * ----------------------------------------------------------------------------
 * Sender side: recordLocalSnapshot() -> collectSnapshotsForSend().
 * Receiver side: applyRemoteSnapshot() -> sampleEntity().
 * Interpolation: linear for position/velocity, slerp for rotation.
 * ========================================================================== */

#include "be/math/types.hpp"
#include "be/networking/net_types.hpp"
#include "platform/export.h"

#include <cstdint>
#include <deque>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace be {
namespace networking {

struct EntitySnapshot {
    uint32_t entityId = 0;
    uint32_t tick = 0;
    float    timestamp = 0.0f;   // seconds, monotonic clock
    math::Vec3 position;
    math::Quat rotation = math::Quat::identity();
    math::Vec3 velocity;

    bool isValid() const { return entityId != 0; }
};

struct RPC {
    uint32_t entityId = 0;
    uint32_t rpcId    = 0;
    std::vector<uint8_t> payload;
    bool     reliable = true;
    uint32_t sequence = 0;    // assigned by RPCQueue::tryPop

    bool isValid() const { return rpcId != 0; }
};

class BE_API RPCQueue {
public:
    RPCQueue();
    ~RPCQueue() = default;

    void queue(const RPC& rpc);
    bool tryPop(RPC& out);
    size_t size() const { return m_pending.size(); }
    void clear();

    void markSent(uint32_t sequence, const RPC& rpc);
    bool acknowledge(uint32_t sequence);
    void resendUnacked(std::vector<RPC>& out) const;

    size_t unackedCount() const { return m_unacked.size(); }
    size_t pendingCount() const { return m_pending.size(); }

private:
    std::deque<RPC> m_pending;
    std::unordered_map<uint32_t, RPC> m_unacked;
    uint32_t m_nextSequence = 1;   // 0 reserved for "unassigned"
};

class BE_API InterpolationBuffer {
public:
    InterpolationBuffer();
    ~InterpolationBuffer() = default;

    void push(const EntitySnapshot& snap);
    bool sample(float time, EntitySnapshot& out) const;
    void clear();
    size_t size() const { return m_history.size(); }
    bool empty() const { return m_history.empty(); }

    static constexpr size_t MAX_HISTORY = 32;

private:
    std::deque<EntitySnapshot> m_history;
};

class BE_API ReplicationManager {
public:
    ReplicationManager();
    ~ReplicationManager() = default;

    void registerEntity(uint32_t entityId);
    void unregisterEntity(uint32_t entityId);
    bool isRegistered(uint32_t entityId) const;

    void recordLocalSnapshot(const EntitySnapshot& snap);
    void collectSnapshotsForSend(uint32_t maxCount,
                                 std::vector<EntitySnapshot>& out) const;

    void applyRemoteSnapshot(const EntitySnapshot& snap);
    bool sampleEntity(uint32_t entityId, float time,
                      EntitySnapshot& out) const;

    RPCQueue& rpcQueue() { return m_rpcQueue; }
    const RPCQueue& rpcQueue() const { return m_rpcQueue; }

    uint32_t currentTick() const { return m_currentTick; }
    void setCurrentTick(uint32_t tick) { m_currentTick = tick; }
    void advanceTick() { ++m_currentTick; }

    void clear();

private:
    uint32_t m_currentTick = 0;
    std::unordered_set<uint32_t> m_registered;
    std::unordered_map<uint32_t, EntitySnapshot> m_localLatest;
    std::unordered_map<uint32_t, InterpolationBuffer> m_remoteBuffers;
    RPCQueue m_rpcQueue;
};

} // namespace networking
} // namespace be

#endif // BE_NETWORKING_REPLICATION_HPP
