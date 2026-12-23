#ifndef BE_NETWORKING_NET_TYPES_HPP
#define BE_NETWORKING_NET_TYPES_HPP

/* ============================================================================
 * Basicengine - networking: shared types
 * ----------------------------------------------------------------------------
 * Pure C++17, zero OS / JNI / Win32 / Cocoa / Metal / ObjC headers (Rule 1).
 * ========================================================================== */

#include "platform/export.h"

#include <cstdint>
#include <cstddef>
#include <string>

namespace be {
namespace networking {

// Upper bound on a single UDP payload (fits typical Ethernet MTU without
// fragmentation). TCP streams may be chunked larger at a higher layer.
constexpr size_t BE_NET_MAX_PACKET_SIZE = 1400;

constexpr size_t BE_NET_MAX_HOST_LEN = 256;
constexpr size_t BE_NET_MAX_ENTITIES_PER_BATCH = 64;

// ----------------------------------------------------------------------------
// Socket type / result / lifecycle
// ----------------------------------------------------------------------------
enum class SocketType : uint8_t {
    UDP = 0,
    TCP = 1
};

enum class SocketResult : int32_t {
    Ok = 0,
    WouldBlock,
    Closed,
    Timeout,
    InvalidAddress,
    AlreadyOpen,
    NotOpen,
    NotSupported,
    Error
};

enum class SocketState : uint8_t {
    Closed = 0,
    Opened,
    Bound,
    Listening,
    Connected
};

// ----------------------------------------------------------------------------
// Address: host + port. `host` may be a hostname or a numeric literal.
// ----------------------------------------------------------------------------
struct Address {
    std::string host;
    uint16_t    port = 0;

    Address() = default;
    Address(const char* h, uint16_t p)      : host(h ? h : ""), port(p) {}
    Address(const std::string& h, uint16_t p) : host(h), port(p) {}

    bool isValid() const { return !host.empty() && port > 0; }
    bool isAny() const {
        return host.empty() || host == "0.0.0.0" || host == "*";
    }

    bool operator==(const Address& o) const { return host == o.host && port == o.port; }
    bool operator!=(const Address& o) const { return !(*this == o); }
};

} // namespace networking
} // namespace be

#endif // BE_NETWORKING_NET_TYPES_HPP
