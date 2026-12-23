#include "be/networking/replication.hpp"

#include <algorithm>

namespace be {
namespace networking {

// ============================================================================
// RPCQueue
// ============================================================================

RPCQueue::RPCQueue() = default;

void RPCQueue::queue(const RPC& rpc) {
    m_pending.push_back(rpc);
}

bool RPCQueue::tryPop(RPC& out) {
    if (m_pending.empty()) return false;
    out = m_pending.front();
    out.sequence = m_nextSequence++;
    m_pending.pop_front();
    return true;
}

void RPCQueue::clear() {
    m_pending.clear();
    m_unacked.clear();
    // Keep m_nextSequence monotonic across clears so sequence numbers are
    // never reused for a different RPC.
}

void RPCQueue::markSent(uint32_t sequence, const RPC& rpc) {
    RPC stored = rpc;
    stored.sequence = sequence;
    m_unacked[sequence] = std::move(stored);
}

bool RPCQueue::acknowledge(uint32_t sequence) {
    return m_unacked.erase(sequence) > 0;
}

void RPCQueue::resendUnacked(std::vector<RPC>& out) const {
    out.clear();
    out.reserve(m_unacked.size());
    for (const auto& kv : m_unacked) {
        out.push_back(kv.second);
    }
    std::sort(out.begin(), out.end(),
              [](const RPC& a, const RPC& b) {
                  return static_cast<int32_t>(a.sequence - b.sequence) < 0;
              });
}

// ============================================================================
// InterpolationBuffer
// ============================================================================

InterpolationBuffer::InterpolationBuffer() = default;

void InterpolationBuffer::push(const EntitySnapshot& snap) {
    // Keep history sorted by timestamp (snapshots may arrive out of order
    // over UDP).
    auto it = m_history.begin();
    while (it != m_history.end() && it->timestamp < snap.timestamp) ++it;

    if (it != m_history.end() && it->timestamp == snap.timestamp) {
        *it = snap;   // replace equal-timestamp snapshot
    } else {
        m_history.insert(it, snap);
    }

    while (m_history.size() > MAX_HISTORY) {
        m_history.pop_front();
    }
}

bool InterpolationBuffer::sample(float time, EntitySnapshot& out) const {
    if (m_history.empty()) return false;

    if (m_history.size() == 1 || time <= m_history.front().timestamp) {
        out = m_history.front();
        return true;
    }
    if (time >= m_history.back().timestamp) {
        out = m_history.back();
        return true;
    }

    for (size_t i = 0; i + 1 < m_history.size(); ++i) {
        const EntitySnapshot& a = m_history[i];
        const EntitySnapshot& b = m_history[i + 1];
        if (time >= a.timestamp && time <= b.timestamp) {
            const float span = b.timestamp - a.timestamp;
            const float t    = (span > 0.0f)
                               ? (time - a.timestamp) / span
                               : 0.0f;

            out.entityId  = a.entityId;
            out.tick      = (t < 0.5f) ? a.tick : b.tick;
            out.timestamp = time;
            out.position  = math::lerp(a.position, b.position, t);
            out.rotation  = math::slerp(a.rotation, b.rotation, t);
            out.velocity  = math::lerp(a.velocity, b.velocity, t);
            return true;
        }
    }

    // Fallback (shouldn't happen for sorted data).
    out = m_history.back();
    return true;
}

void InterpolationBuffer::clear() {
    m_history.clear();
}

// ============================================================================
// ReplicationManager
// ============================================================================

ReplicationManager::ReplicationManager() = default;

void ReplicationManager::registerEntity(uint32_t entityId) {
    if (entityId == 0) return;   // 0 reserved
    m_registered.insert(entityId);
}

void ReplicationManager::unregisterEntity(uint32_t entityId) {
    m_registered.erase(entityId);
    m_localLatest.erase(entityId);
    m_remoteBuffers.erase(entityId);
}

bool ReplicationManager::isRegistered(uint32_t entityId) const {
    return m_registered.count(entityId) > 0;
}

void ReplicationManager::recordLocalSnapshot(const EntitySnapshot& snap) {
    if (snap.entityId == 0) return;
    if (!isRegistered(snap.entityId)) return;
    m_localLatest[snap.entityId] = snap;
}

void ReplicationManager::collectSnapshotsForSend(
    uint32_t maxCount, std::vector<EntitySnapshot>& out) const {
    out.clear();
    if (maxCount == 0) return;

    out.reserve(std::min<size_t>(maxCount, m_localLatest.size()));
    for (const auto& kv : m_localLatest) {
        if (out.size() >= maxCount) break;
        if (isRegistered(kv.first)) out.push_back(kv.second);
    }
}

void ReplicationManager::applyRemoteSnapshot(const EntitySnapshot& snap) {
    if (snap.entityId == 0) return;
    m_remoteBuffers[snap.entityId].push(snap);
}

bool ReplicationManager::sampleEntity(uint32_t entityId, float time,
                                      EntitySnapshot& out) const {
    auto it = m_remoteBuffers.find(entityId);
    if (it == m_remoteBuffers.end()) return false;
    return it->second.sample(time, out);
}

void ReplicationManager::clear() {
    m_currentTick = 0;
    m_registered.clear();
    m_localLatest.clear();
    m_remoteBuffers.clear();
    m_rpcQueue.clear();
}

} // namespace networking
} // namespace be
