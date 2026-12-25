#include "be/networking/socket.hpp"

#include <cstring>
#include <string>

/* ----------------------------------------------------------------------------
 * Compile-time platform selection. Only include OS headers when a usable
 * socket stack is actually present (mirrors gfx_gl.cpp's __has_include
 * pattern). When nothing is available, every socket op returns
 * NotSupported — core code never sees OS headers.
 * -------------------------------------------------------------------------- */
#if defined(_WIN32) || defined(_WIN64)
#  if defined(__has_include)
#    if __has_include(<winsock2.h>)
#      define BE_PLATFORM_WINSOCK 1
#    endif
#  endif
#elif defined(__linux__) || defined(__APPLE__) || defined(__ANDROID__) || defined(__unix__)
#  if defined(__has_include)
#    if __has_include(<sys/socket.h>)
#      define BE_PLATFORM_POSIX 1
#    endif
#  endif
#endif

#ifdef BE_PLATFORM_WINSOCK
#  include <winsock2.h>
#  include <ws2tcpip.h>
#  include <windows.h>
#  pragma comment(lib, "ws2_32.lib")
#elif defined(BE_PLATFORM_POSIX)
#  include <sys/types.h>
#  include <sys/socket.h>
#  include <netinet/in.h>
#  include <arpa/inet.h>
#  include <netdb.h>
#  include <unistd.h>
#  include <fcntl.h>
#  include <errno.h>
#endif

namespace be {
namespace networking {

#if defined(BE_PLATFORM_WINSOCK)

namespace {
// One-time WSA init (runs before main()).
struct WsaInit {
    WsaInit() {
        WSADATA d;
        WSAStartup(MAKEWORD(2, 2), &d);
    }
    ~WsaInit() { WSACleanup(); }
};
WsaInit g_wsaInit;

std::string winErrorString(int code) {
    char* msg = nullptr;
    FormatMessageA(
        FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM |
        FORMAT_MESSAGE_IGNORE_INSERTS,
        nullptr, static_cast<DWORD>(code),
        MAKELANGID(LANG_NEUTRAL, SUBLANG_DEFAULT),
        reinterpret_cast<LPSTR>(&msg), 0, nullptr);
    std::string result = msg ? msg : "Unknown error";
    if (msg) LocalFree(msg);
    while (!result.empty() &&
           (result.back() == '\r' || result.back() == '\n')) {
        result.pop_back();
    }
    return result;
}
} // namespace

#elif defined(BE_PLATFORM_POSIX)

namespace {
std::string posixErrorString(int code) { return std::strerror(code); }
} // namespace

#endif

#if defined(BE_PLATFORM_WINSOCK) || defined(BE_PLATFORM_POSIX)
namespace {

// Resolve `addr` into a sockaddr_storage. IPv4 only for now (simplest, most
// compatible). Returns false if the host cannot be resolved.
bool resolveAddress(const Address& addr, int sockType,
                    struct sockaddr_storage& outStorage, int& outLen) {
    std::memset(&outStorage, 0, sizeof(outStorage));
    struct sockaddr_in* v4 = reinterpret_cast<struct sockaddr_in*>(&outStorage);
    v4->sin_family = AF_INET;
    v4->sin_port   = htons(addr.port);

    if (addr.host.empty() || addr.host == "0.0.0.0" || addr.host == "*") {
        v4->sin_addr.s_addr = INADDR_ANY;
        outLen = sizeof(struct sockaddr_in);
        return true;
    }
    if (inet_pton(AF_INET, addr.host.c_str(), &v4->sin_addr) == 1) {
        outLen = sizeof(struct sockaddr_in);
        return true;
    }

    struct addrinfo hints;
    std::memset(&hints, 0, sizeof(hints));
    hints.ai_family   = AF_INET;
    hints.ai_socktype = sockType;

    struct addrinfo* result = nullptr;
    const std::string portStr = std::to_string(addr.port);
    if (getaddrinfo(addr.host.c_str(), portStr.c_str(),
                    &hints, &result) != 0 || !result) {
        return false;
    }
    const size_t copyLen = result->ai_addrlen;
    if (copyLen > sizeof(outStorage)) {
        freeaddrinfo(result);
        return false;
    }
    std::memcpy(&outStorage, result->ai_addr, copyLen);
    outLen = static_cast<int>(copyLen);
    freeaddrinfo(result);
    return true;
}

} // namespace
#endif

// ============================================================================
// Socket
// ============================================================================

Socket::Socket() = default;
Socket::~Socket() { close(); }

Socket::Socket(Socket&& other) noexcept
    : m_type(other.m_type)
    , m_state(other.m_state)
    , m_handle(other.m_handle)
    , m_valid(other.m_valid)
    , m_lastError(other.m_lastError) {
    other.m_valid  = false;
    other.m_handle = 0;
    other.m_state  = SocketState::Closed;
}

Socket& Socket::operator=(Socket&& other) noexcept {
    if (this != &other) {
        close();
        m_type      = other.m_type;
        m_state     = other.m_state;
        m_handle    = other.m_handle;
        m_valid     = other.m_valid;
        m_lastError = other.m_lastError;
        other.m_valid  = false;
        other.m_handle = 0;
        other.m_state  = SocketState::Closed;
    }
    return *this;
}

void Socket::setError(int code) { m_lastError = code; }

const char* Socket::lastErrorString() const {
#if defined(BE_PLATFORM_WINSOCK) || defined(BE_PLATFORM_POSIX)
    static thread_local std::string s_cache;
    if (m_lastError == 0) return "no error";
#  ifdef BE_PLATFORM_WINSOCK
    s_cache = winErrorString(m_lastError);
#  else
    s_cache = posixErrorString(m_lastError);
#  endif
    return s_cache.c_str();
#else
    return "socket layer not available";
#endif
}

SocketResult Socket::open(SocketType type) {
    if (m_valid) return SocketResult::AlreadyOpen;

#if defined(BE_PLATFORM_WINSOCK) || defined(BE_PLATFORM_POSIX)
    const int domain = AF_INET;
    const int stype  = (type == SocketType::UDP) ? SOCK_DGRAM : SOCK_STREAM;
    const int proto  = (type == SocketType::UDP) ? IPPROTO_UDP : IPPROTO_TCP;

#  ifdef BE_PLATFORM_WINSOCK
    SOCKET s = ::socket(domain, stype, proto);
    if (s == INVALID_SOCKET) {
        setError(WSAGetLastError());
        return SocketResult::Error;
    }
    m_handle = static_cast<uintptr_t>(s);
#  else
    int s = ::socket(domain, stype, proto);
    if (s < 0) {
        setError(errno);
        return SocketResult::Error;
    }
    m_handle = static_cast<uintptr_t>(s);
#  endif

    m_type      = type;
    m_state     = SocketState::Opened;
    m_valid     = true;
    m_lastError = 0;

    if (setNonBlocking(true) != SocketResult::Ok) {
        close();
        return SocketResult::Error;
    }
    return SocketResult::Ok;
#else
    (void)type;
    return SocketResult::NotSupported;
#endif
}

void Socket::close() {
#if defined(BE_PLATFORM_WINSOCK)
    if (m_valid) ::closesocket(static_cast<SOCKET>(m_handle));
#elif defined(BE_PLATFORM_POSIX)
    if (m_valid) ::close(static_cast<int>(m_handle));
#endif
    m_valid  = false;
    m_handle = 0;
    m_state  = SocketState::Closed;
}

SocketResult Socket::setNonBlocking(bool nonBlocking) {
    if (!m_valid) return SocketResult::NotOpen;

    setError(0);

#if defined(BE_PLATFORM_WINSOCK)
    u_long mode = nonBlocking ? 1 : 0;
    if (ioctlsocket(static_cast<SOCKET>(m_handle), FIONBIO, &mode) != 0) {
        setError(WSAGetLastError());
        return SocketResult::Error;
    }
    return SocketResult::Ok;
#elif defined(BE_PLATFORM_POSIX)
    const int fd = static_cast<int>(m_handle);
    int flags = fcntl(fd, F_GETFL, 0);
    if (flags < 0) { setError(errno); return SocketResult::Error; }
    flags = nonBlocking ? (flags | O_NONBLOCK) : (flags & ~O_NONBLOCK);
    if (fcntl(fd, F_SETFL, flags) < 0) {
        setError(errno);
        return SocketResult::Error;
    }
    return SocketResult::Ok;
#else
    (void)nonBlocking;
    return SocketResult::NotSupported;
#endif
}

SocketResult Socket::setReuseAddress(bool reuse) {
    if (!m_valid) return SocketResult::NotOpen;

    setError(0);

#if defined(BE_PLATFORM_WINSOCK)
    const int opt = reuse ? 1 : 0;
    if (setsockopt(static_cast<SOCKET>(m_handle), SOL_SOCKET, SO_REUSEADDR,
                   reinterpret_cast<const char*>(&opt), sizeof(opt)) != 0) {
        setError(WSAGetLastError());
        return SocketResult::Error;
    }
    return SocketResult::Ok;
#elif defined(BE_PLATFORM_POSIX)
    const int opt = reuse ? 1 : 0;
    if (setsockopt(static_cast<int>(m_handle), SOL_SOCKET, SO_REUSEADDR,
                   &opt, sizeof(opt)) != 0) {
        setError(errno);
        return SocketResult::Error;
    }
    return SocketResult::Ok;
#else
    (void)reuse;
    return SocketResult::NotSupported;
#endif
}

SocketResult Socket::bind(const Address& addr) {
    if (!m_valid) return SocketResult::NotOpen;
    if (!addr.isValid()) return SocketResult::InvalidAddress;

    setError(0);

#if defined(BE_PLATFORM_WINSOCK) || defined(BE_PLATFORM_POSIX)
    struct sockaddr_storage storage;
    int len = 0;
    const int sockType = (m_type == SocketType::UDP) ? SOCK_DGRAM : SOCK_STREAM;
    if (!resolveAddress(addr, sockType, storage, len)) {
        return SocketResult::InvalidAddress;
    }

#  ifdef BE_PLATFORM_WINSOCK
    if (::bind(static_cast<SOCKET>(m_handle),
               reinterpret_cast<const struct sockaddr*>(&storage), len) != 0) {
        setError(WSAGetLastError());
        return SocketResult::Error;
    }
#  else
    if (::bind(static_cast<int>(m_handle),
               reinterpret_cast<const struct sockaddr*>(&storage),
               static_cast<socklen_t>(len)) != 0) {
        setError(errno);
        return SocketResult::Error;
    }
#  endif

    m_state = SocketState::Bound;
    return SocketResult::Ok;
#else
    return SocketResult::NotSupported;
#endif
}

SocketResult Socket::sendTo(const Address& dst, const void* data, size_t len,
                            size_t& outBytesSent) {
    outBytesSent = 0;
    if (!m_valid) return SocketResult::NotOpen;
    if (!data && len > 0) return SocketResult::Error;
    if (!dst.isValid()) return SocketResult::InvalidAddress;

    setError(0);

#if defined(BE_PLATFORM_WINSOCK) || defined(BE_PLATFORM_POSIX)
    struct sockaddr_storage storage;
    int addrLen = 0;
    const int sockType = (m_type == SocketType::UDP) ? SOCK_DGRAM : SOCK_STREAM;
    if (!resolveAddress(dst, sockType, storage, addrLen)) {
        return SocketResult::InvalidAddress;
    }

#  ifdef BE_PLATFORM_WINSOCK
    const int sent = ::sendto(
        static_cast<SOCKET>(m_handle),
        static_cast<const char*>(data),
        static_cast<int>(len), 0,
        reinterpret_cast<const struct sockaddr*>(&storage), addrLen);
    if (sent == SOCKET_ERROR) {
        const int err = WSAGetLastError();
        setError(err);
        return err == WSAEWOULDBLOCK ? SocketResult::WouldBlock
                                     : SocketResult::Error;
    }
#  else
    const ssize_t sent = ::sendto(
        static_cast<int>(m_handle), data, len, 0,
        reinterpret_cast<const struct sockaddr*>(&storage),
        static_cast<socklen_t>(addrLen));
    if (sent < 0) {
        const int err = errno;
        setError(err);
        return (err == EAGAIN || err == EWOULDBLOCK)
                   ? SocketResult::WouldBlock : SocketResult::Error;
    }
#  endif

    outBytesSent = static_cast<size_t>(sent);
    return SocketResult::Ok;
#else
    (void)dst;
    return SocketResult::NotSupported;
#endif
}

SocketResult Socket::recvFrom(Address& outSrc, void* buffer, size_t bufSize,
                              size_t& outBytesReceived) {
    outBytesReceived = 0;
    if (!m_valid) return SocketResult::NotOpen;
    if (!buffer && bufSize > 0) return SocketResult::Error;

    setError(0);

#if defined(BE_PLATFORM_WINSOCK) || defined(BE_PLATFORM_POSIX)
    struct sockaddr_storage from;
    std::memset(&from, 0, sizeof(from));
#  ifdef BE_PLATFORM_WINSOCK
    int fromLen = sizeof(from);
    const int received = ::recvfrom(
        static_cast<SOCKET>(m_handle),
        static_cast<char*>(buffer), static_cast<int>(bufSize), 0,
        reinterpret_cast<struct sockaddr*>(&from), &fromLen);
    if (received == SOCKET_ERROR) {
        const int err = WSAGetLastError();
        setError(err);
        return err == WSAEWOULDBLOCK ? SocketResult::WouldBlock
                                     : SocketResult::Error;
    }
#  else
    socklen_t fromLen = sizeof(from);
    const ssize_t received = ::recvfrom(
        static_cast<int>(m_handle), buffer, bufSize, 0,
        reinterpret_cast<struct sockaddr*>(&from), &fromLen);
    if (received < 0) {
        const int err = errno;
        setError(err);
        return (err == EAGAIN || err == EWOULDBLOCK)
                   ? SocketResult::WouldBlock : SocketResult::Error;
    }
#  endif

    // Convert the source sockaddr back into Address form.
    char hostBuf[BE_NET_MAX_HOST_LEN] = {0};
    uint16_t port = 0;
    if (from.ss_family == AF_INET) {
        auto* v4 = reinterpret_cast<struct sockaddr_in*>(&from);
        inet_ntop(AF_INET, &v4->sin_addr, hostBuf, sizeof(hostBuf));
        port = ntohs(v4->sin_port);
    }
    outSrc.host = hostBuf;
    outSrc.port = port;

    outBytesReceived = static_cast<size_t>(received);
    return SocketResult::Ok;
#else
    (void)outSrc;
    return SocketResult::NotSupported;
#endif
}

SocketResult Socket::listen(const Address& addr, int backlog) {
    if (!m_valid) return SocketResult::NotOpen;
    if (m_type != SocketType::TCP) return SocketResult::NotSupported;
    if (!addr.isValid()) return SocketResult::InvalidAddress;

    setError(0);

#if defined(BE_PLATFORM_WINSOCK) || defined(BE_PLATFORM_POSIX)
    // Auto-bind if the caller hasn't done so already.
    if (m_state == SocketState::Opened) {
        SocketResult br = bind(addr);
        if (br != SocketResult::Ok) return br;
    }

#  ifdef BE_PLATFORM_WINSOCK
    if (::listen(static_cast<SOCKET>(m_handle), backlog) != 0) {
        setError(WSAGetLastError());
        return SocketResult::Error;
    }
#  else
    if (::listen(static_cast<int>(m_handle), backlog) != 0) {
        setError(errno);
        return SocketResult::Error;
    }
#  endif

    m_state = SocketState::Listening;
    return SocketResult::Ok;
#else
    (void)backlog;
    return SocketResult::NotSupported;
#endif
}

SocketResult Socket::accept(Socket& outClient) {
    if (!m_valid) return SocketResult::NotOpen;
    if (m_state != SocketState::Listening) return SocketResult::Error;

    setError(0);

#if defined(BE_PLATFORM_WINSOCK) || defined(BE_PLATFORM_POSIX)
    struct sockaddr_storage peer;
    std::memset(&peer, 0, sizeof(peer));

#  ifdef BE_PLATFORM_WINSOCK
    int peerLen = sizeof(peer);
    SOCKET client = ::accept(
        static_cast<SOCKET>(m_handle),
        reinterpret_cast<struct sockaddr*>(&peer), &peerLen);
    if (client == INVALID_SOCKET) {
        const int err = WSAGetLastError();
        setError(err);
        return err == WSAEWOULDBLOCK ? SocketResult::WouldBlock
                                     : SocketResult::Error;
    }
    // Close any prior handle the caller's Socket was holding.
    outClient.close();
    outClient.m_handle = static_cast<uintptr_t>(client);
#  else
    socklen_t peerLen = sizeof(peer);
    int client = ::accept(
        static_cast<int>(m_handle),
        reinterpret_cast<struct sockaddr*>(&peer), &peerLen);
    if (client < 0) {
        const int err = errno;
        setError(err);
        return (err == EAGAIN || err == EWOULDBLOCK)
                   ? SocketResult::WouldBlock : SocketResult::Error;
    }
    // Close any prior handle the caller's Socket was holding.
    outClient.close();
    outClient.m_handle = static_cast<uintptr_t>(client);
#  endif

    outClient.m_type      = SocketType::TCP;
    outClient.m_state     = SocketState::Connected;
    outClient.m_valid     = true;
    outClient.m_lastError = 0;
    outClient.setNonBlocking(true);
    return SocketResult::Ok;
#else
    (void)outClient;
    return SocketResult::NotSupported;
#endif
}

SocketResult Socket::connect(const Address& addr) {
    if (!m_valid) return SocketResult::NotOpen;
    if (!addr.isValid()) return SocketResult::InvalidAddress;

    setError(0);

#if defined(BE_PLATFORM_WINSOCK) || defined(BE_PLATFORM_POSIX)
    struct sockaddr_storage storage;
    int len = 0;
    const int sockType = (m_type == SocketType::UDP) ? SOCK_DGRAM : SOCK_STREAM;
    if (!resolveAddress(addr, sockType, storage, len)) {
        return SocketResult::InvalidAddress;
    }

#  ifdef BE_PLATFORM_WINSOCK
    if (::connect(static_cast<SOCKET>(m_handle),
                  reinterpret_cast<const struct sockaddr*>(&storage), len) != 0) {
        const int err = WSAGetLastError();
        setError(err);
        if (err == WSAEWOULDBLOCK || err == WSAEINPROGRESS) {
            return SocketResult::WouldBlock;
        }
        return SocketResult::Error;
    }
#  else
    if (::connect(static_cast<int>(m_handle),
                  reinterpret_cast<const struct sockaddr*>(&storage),
                  static_cast<socklen_t>(len)) != 0) {
        const int err = errno;
        setError(err);
        if (err == EINPROGRESS || err == EAGAIN || err == EWOULDBLOCK) {
            return SocketResult::WouldBlock;
        }
        return SocketResult::Error;
    }
#  endif

    m_state = SocketState::Connected;
    return SocketResult::Ok;
#else
    return SocketResult::NotSupported;
#endif
}

SocketResult Socket::send(const void* data, size_t len, size_t& outBytesSent) {
    outBytesSent = 0;
    if (!m_valid) return SocketResult::NotOpen;
    if (m_state != SocketState::Connected) return SocketResult::Error;
    if (!data && len > 0) return SocketResult::Error;

    setError(0);

#if defined(BE_PLATFORM_WINSOCK)
    const int sent = ::send(static_cast<SOCKET>(m_handle),
                            static_cast<const char*>(data),
                            static_cast<int>(len), 0);
    if (sent == SOCKET_ERROR) {
        const int err = WSAGetLastError();
        setError(err);
        return err == WSAEWOULDBLOCK ? SocketResult::WouldBlock
                                     : SocketResult::Error;
    }
    outBytesSent = static_cast<size_t>(sent);
    return SocketResult::Ok;
#elif defined(BE_PLATFORM_POSIX)
#  ifdef MSG_NOSIGNAL
    constexpr int kSendFlags = MSG_NOSIGNAL;
#  else
    constexpr int kSendFlags = 0;
#  endif
    const ssize_t sent = ::send(static_cast<int>(m_handle), data, len,
                                kSendFlags);
    if (sent < 0) {
        const int err = errno;
        setError(err);
        return (err == EAGAIN || err == EWOULDBLOCK)
                   ? SocketResult::WouldBlock : SocketResult::Error;
    }
    outBytesSent = static_cast<size_t>(sent);
    return SocketResult::Ok;
#else
    return SocketResult::NotSupported;
#endif
}

SocketResult Socket::recv(void* buffer, size_t bufSize,
                          size_t& outBytesReceived) {
    outBytesReceived = 0;
    if (!m_valid) return SocketResult::NotOpen;
    if (m_state != SocketState::Connected) return SocketResult::Error;
    if (!buffer && bufSize > 0) return SocketResult::Error;

    setError(0);

#if defined(BE_PLATFORM_WINSOCK)
    const int received = ::recv(static_cast<SOCKET>(m_handle),
                                static_cast<char*>(buffer),
                                static_cast<int>(bufSize), 0);
    if (received == SOCKET_ERROR) {
        const int err = WSAGetLastError();
        setError(err);
        return err == WSAEWOULDBLOCK ? SocketResult::WouldBlock
                                     : SocketResult::Error;
    }
    if (received == 0) return SocketResult::Closed;
    outBytesReceived = static_cast<size_t>(received);
    return SocketResult::Ok;
#elif defined(BE_PLATFORM_POSIX)
    const ssize_t received = ::recv(static_cast<int>(m_handle),
                                    buffer, bufSize, 0);
    if (received < 0) {
        const int err = errno;
        setError(err);
        return (err == EAGAIN || err == EWOULDBLOCK)
                   ? SocketResult::WouldBlock : SocketResult::Error;
    }
    if (received == 0) return SocketResult::Closed;
    outBytesReceived = static_cast<size_t>(received);
    return SocketResult::Ok;
#else
    return SocketResult::NotSupported;
#endif
}

} // namespace networking
} // namespace be
