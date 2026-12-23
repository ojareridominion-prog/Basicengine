#ifndef BE_NETWORKING_SESSION_HPP
#define BE_NETWORKING_SESSION_HPP

/* ============================================================================
 * Basicengine - networking: session state machine
 * ----------------------------------------------------------------------------
 * Connection lifecycle + sequence/ack tracking + heartbeat timeouts.
 * Transport-agnostic: caller feeds incoming sequence numbers and acks from
 * its transport layer, and calls update() with elapsed time.
 *
 * Sequences are 32-bit wrapping; "newer" uses signed difference so 2^32
 * wraparound is handled correctly.
 * ========================================================================== */

#include "be/networking/net_types.hpp"
#include "platform/export.h"

#include <cstdint>
#include <map>
#include <string>
#include <unordered_map>
#include <vector>

namespace be {
namespace networking {

enum class SessionState : uint8_t {
    Disconnected = 0,
    Connecting,
    Connected,
    Disconnecting,
    TimedOut
};

struct LobbyMetadata {
    uint32_t roomId = 0;
    std::string roomName;
    uint32_t maxPlayers = 8;
    std::vector<uint32_t> playerIds;
    std::map<std::string, std::string> customData;

    bool   isFull() const { return playerIds.size() >= maxPlayers; }
    size_t playerCount() const { return playerIds.size(); }

    bool hasPlayer(uint32_t id) const;
    bool addPlayer(uint32_t id);
    bool removePlayer(uint32_t id);
};

class BE_API Session {
public:
    Session();
    ~Session() = default;

    // ---- State machine ---------------------------------------------------
    SessionState state() const { return m_state; }
    bool isConnected() const { return m_state == SessionState::Connected; }

    void beginConnect();
    void confirmConnected();
    void beginDisconnect();
    void confirmDisconnected();
    void timeout();

    // ---- Metadata --------------------------------------------------------
    LobbyMetadata& lobby() { return m_lobby; }
    const LobbyMetadata& lobby() const { return m_lobby; }

    // ---- Outgoing sequence ----------------------------------------------
    uint32_t nextOutgoingSequence();
    void recordOutgoingPacket(uint32_t seq, float now);
    void processAck(uint32_t ackedSeq, float now);

    // ---- Incoming sequence ----------------------------------------------
    // Returns true iff `seq` is new (not duplicate / not too old).
    bool processIncomingSequence(uint32_t seq);
    uint32_t highestReceivedSequence() const { return m_highestReceived; }
    bool hasReceivedAnything() const { return m_hasReceivedAny; }
    bool hasPendingAck() const { return m_pendingAck; }
    void clearPendingAck() { m_pendingAck = false; }

    // ---- Heartbeat -------------------------------------------------------
    void update(float dt);
    void receiveHeartbeat();
    void setHeartbeatInterval(float seconds);
    void setHeartbeatTimeout(float seconds);
    bool heartbeatTimedOut() const;
    float timeSinceLastHeartbeat() const { return m_timeSinceLastHeartbeat; }

    // ---- RTT -------------------------------------------------------------
    float rttSeconds() const { return m_rttSeconds; }
    uint32_t lastAckedSequence() const { return m_lastAcked; }
    bool hasAcked() const { return m_hasLastAcked; }

    // ---- Statistics ------------------------------------------------------
    uint32_t totalPacketsSent() const { return m_totalSent; }
    uint32_t totalPacketsReceived() const { return m_totalReceived; }
    uint32_t totalDuplicatePackets() const { return m_totalDuplicates; }

    void reset();

private:
    SessionState m_state = SessionState::Disconnected;
    LobbyMetadata m_lobby;

    // Outgoing
    uint32_t m_outgoingSeq = 0;
    uint32_t m_lastAcked = 0;
    bool     m_hasLastAcked = false;
    std::unordered_map<uint32_t, float> m_sendTimes;

    // Incoming window
    uint32_t m_highestReceived = 0;
    uint64_t m_receivedWindow = 0;
    bool     m_hasReceivedAny = false;
    bool     m_pendingAck = false;

    // Heartbeat
    float m_timeSinceLastHeartbeat = 0.0f;
    float m_heartbeatInterval = 1.0f;
    float m_heartbeatTimeout  = 5.0f;

    // RTT (exponential moving average)
    float m_rttSeconds = 0.0f;
    bool  m_hasRttSample = false;

    // Stats
    uint32_t m_totalSent = 0;
    uint32_t m_totalReceived = 0;
    uint32_t m_totalDuplicates = 0;
};

// True iff `a` is strictly newer than `b`, handling 32-bit wraparound.
inline bool sequenceIsNewer(uint32_t a, uint32_t b) {
    return static_cast<int32_t>(a - b) > 0;
}

} // namespace networking
} // namespace be

#endif // BE_NETWORKING_SESSION_HPP
