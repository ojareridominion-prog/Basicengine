#ifndef BE_NETWORKING_SOCKET_HPP
#define BE_NETWORKING_SOCKET_HPP

/* ============================================================================
 * Basicengine - networking: non-blocking socket wrapper
 * ----------------------------------------------------------------------------
 * OS socket implementation is isolated behind compile-time platform flags
 * (see src/socket.cpp). When no usable socket stack is detected, every
 * operation returns SocketResult::NotSupported.
 *
 * Not thread-safe; external synchronization is required for shared use.
 * ========================================================================== */

#include "be/networking/net_types.hpp"
#include "platform/export.h"

#include <cstdint>
#include <cstddef>

namespace be {
namespace networking {

class BE_API Socket {
public:
    Socket();
    ~Socket();

    Socket(Socket&& other) noexcept;
    Socket& operator=(Socket&& other) noexcept;
    Socket(const Socket&) = delete;
    Socket& operator=(const Socket&) = delete;

    // ---- Lifecycle -------------------------------------------------------
    SocketResult open(SocketType type);
    void close();
    bool isOpen() const { return m_valid; }
    SocketType type() const { return m_type; }
    SocketState state() const { return m_state; }

    // ---- Configuration ---------------------------------------------------
    SocketResult setNonBlocking(bool nonBlocking);
    SocketResult setReuseAddress(bool reuse);

    // ---- UDP / unconnected datagrams -------------------------------------
    SocketResult bind(const Address& addr);
    SocketResult sendTo(const Address& dst, const void* data, size_t len,
                        size_t& outBytesSent);
    SocketResult recvFrom(Address& outSrc, void* buffer, size_t bufSize,
                          size_t& outBytesReceived);

    // ---- TCP / connected streams -----------------------------------------
    SocketResult listen(const Address& addr, int backlog = 8);
    SocketResult accept(Socket& outClient);
    SocketResult connect(const Address& addr);
    SocketResult send(const void* data, size_t len, size_t& outBytesSent);
    SocketResult recv(void* buffer, size_t bufSize, size_t& outBytesReceived);

    // ---- Error info ------------------------------------------------------
    int         lastErrorCode() const { return m_lastError; }
    const char* lastErrorString() const;

private:
    SocketType  m_type  = SocketType::UDP;
    SocketState m_state = SocketState::Closed;
    uintptr_t   m_handle = 0;
    bool        m_valid  = false;
    int         m_lastError = 0;

    void setError(int code);
};

} // namespace networking
} // namespace be

#endif // BE_NETWORKING_SOCKET_HPP
