#include "be/networking/session.hpp"

#include <algorithm>

namespace be {
namespace networking {

// ============================================================================
// LobbyMetadata
// ============================================================================

bool LobbyMetadata::hasPlayer(uint32_t id) const {
    return std::find(playerIds.begin(), playerIds.end(), id)
           != playerIds.end();
}

bool LobbyMetadata::addPlayer(uint32_t id) {
    if (isFull() || hasPlayer(id)) return false;
    playerIds.push_back(id);
    return true;
}

bool LobbyMetadata::removePlayer(uint32_t id) {
    auto it = std::find(playerIds.begin(), playerIds.end(), id);
    if (it == playerIds.end()) return false;
    playerIds.erase(it);
    return true;
}

// ============================================================================
// Session
// ============================================================================

Session::Session() = default;

void Session::beginConnect() {
    if (m_state == SessionState::Disconnected ||
        m_state == SessionState::TimedOut) {
        // Reset per-connection transport state — a new session starts fresh.
        m_outgoingSeq        = 0;
        m_lastAcked          = 0;
        m_hasLastAcked       = false;
        m_sendTimes.clear();

        m_highestReceived    = 0;
        m_receivedWindow     = 0;
        m_hasReceivedAny     = false;
        m_pendingAck         = false;

        m_rttSeconds         = 0.0f;
        m_hasRttSample       = false;
        m_timeSinceLastHeartbeat = 0.0f;

        m_state = SessionState::Connecting;
    }
}

void Session::confirmConnected() {
    if (m_state == SessionState::Connecting) {
        m_state = SessionState::Connected;
        m_timeSinceLastHeartbeat = 0.0f;
    }
}

void Session::beginDisconnect() {
    if (m_state == SessionState::Connected) {
        m_state = SessionState::Disconnecting;
    }
}

void Session::confirmDisconnected() {
    if (m_state == SessionState::Disconnecting) {
        m_state = SessionState::Disconnected;
    }
}

void Session::timeout() {
    m_state = SessionState::TimedOut;
}

uint32_t Session::nextOutgoingSequence() {
    const uint32_t seq = m_outgoingSeq;
    m_outgoingSeq = seq + 1;   // wraps naturally at 2^32
    ++m_totalSent;
    return seq;
}

void Session::recordOutgoingPacket(uint32_t seq, float now) {
    auto existing = m_sendTimes.find(seq);
    if (existing != m_sendTimes.end()) {
        existing->second = now;   // update timestamp, no eviction
        return;
    }

    constexpr size_t MAX_TRACKED = 256;

    // Evict the oldest tracked sequence if at capacity.
    while (m_sendTimes.size() >= MAX_TRACKED) {
        auto oldest = m_sendTimes.begin();
        for (auto it = m_sendTimes.begin(); it != m_sendTimes.end(); ++it) {
            if (static_cast<int32_t>(it->first - oldest->first) < 0) {
                oldest = it;
            }
        }
        m_sendTimes.erase(oldest);
    }
    m_sendTimes[seq] = now;
}

void Session::processAck(uint32_t ackedSeq, float now) {
    bool  haveSample   = false;
    float bestSendTime = 0.0f;

    for (auto it = m_sendTimes.begin(); it != m_sendTimes.end(); ) {
        // it->first <= ackedSeq  (signed-wrap comparison)
        if (!sequenceIsNewer(it->first, ackedSeq)) {
            if (!haveSample || it->second > bestSendTime) {
                bestSendTime = it->second;
                haveSample   = true;
            }
            it = m_sendTimes.erase(it);
        } else {
            ++it;
        }
    }

    if (haveSample) {
        float sample = now - bestSendTime;
        if (sample < 0.0f) sample = 0.0f;

        if (!m_hasRttSample) {
            m_rttSeconds    = sample;
            m_hasRttSample  = true;
        } else {
            // Exponential moving average, alpha = 1/8.
            m_rttSeconds = m_rttSeconds * 0.875f + sample * 0.125f;
        }
    }

    // Keep lastAcked monotonic — delayed/out-of-order acks must not regress it.
    if (!m_hasLastAcked || sequenceIsNewer(ackedSeq, m_lastAcked)) {
        m_lastAcked    = ackedSeq;
        m_hasLastAcked = true;
    }
}

bool Session::processIncomingSequence(uint32_t seq) {
    ++m_totalReceived;

    if (!m_hasReceivedAny) {
        m_highestReceived = seq;
        m_receivedWindow  = 0;
        m_hasReceivedAny  = true;
        m_pendingAck      = true;
        return true;
    }

    if (seq == m_highestReceived) {
        ++m_totalDuplicates;
        return false;
    }

    if (sequenceIsNewer(seq, m_highestReceived)) {
        const uint32_t diff = seq - m_highestReceived;
        if (diff >= 64) {
            m_receivedWindow = 0;
        } else {
            // Shift the window and set the bit marking the old highest
            // as received: bit (diff-1) corresponds to
            // highestReceived_new - diff == highestReceived_old.
            m_receivedWindow = (m_receivedWindow << diff)
                             | (1ULL << (diff - 1));
        }
        m_highestReceived = seq;
        m_pendingAck      = true;
        return true;
    }

    // seq is older than the highest we have seen.
    const uint32_t diff = m_highestReceived - seq;
    if (diff >= 64) {
        ++m_totalDuplicates;
        return false;
    }
    const uint64_t mask = 1ULL << (diff - 1);
    if (m_receivedWindow & mask) {
        ++m_totalDuplicates;
        return false;
    }
    m_receivedWindow |= mask;
    m_pendingAck      = true;
    return true;
}

void Session::update(float dt) {
    if (dt > 0.0f) m_timeSinceLastHeartbeat += dt;
}

void Session::receiveHeartbeat() {
    m_timeSinceLastHeartbeat = 0.0f;
}

void Session::setHeartbeatInterval(float seconds) {
    if (seconds > 0.0f) m_heartbeatInterval = seconds;
}

void Session::setHeartbeatTimeout(float seconds) {
    if (seconds > 0.0f) m_heartbeatTimeout = seconds;
}

bool Session::heartbeatTimedOut() const {
    return m_timeSinceLastHeartbeat > m_heartbeatTimeout;
}

void Session::reset() {
    m_state = SessionState::Disconnected;
    m_lobby = LobbyMetadata{};

    m_outgoingSeq   = 0;
    m_lastAcked     = 0;
    m_hasLastAcked  = false;
    m_sendTimes.clear();

    m_highestReceived = 0;
    m_receivedWindow  = 0;
    m_hasReceivedAny  = false;
    m_pendingAck      = false;

    m_timeSinceLastHeartbeat = 0.0f;
    m_rttSeconds    = 0.0f;
    m_hasRttSample  = false;

    m_totalSent       = 0;
    m_totalReceived   = 0;
    m_totalDuplicates = 0;
}

} // namespace networking
} // namespace be
