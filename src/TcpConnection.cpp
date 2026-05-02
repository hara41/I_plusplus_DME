// SPDX-License-Identifier: MIT
#include "iplusplusdme/TcpConnection.hpp"
#include "iplusplusdme/Protocol.hpp"

#include <cstring>
#include <mutex>
#include <string>

#if defined(_WIN32)
#  ifndef WIN32_LEAN_AND_MEAN
#    define WIN32_LEAN_AND_MEAN
#  endif
#  include <winsock2.h>
#  include <ws2tcpip.h>
#  pragma comment(lib, "ws2_32.lib")
   using socket_t = SOCKET;
   inline constexpr socket_t kInvalidSocket = INVALID_SOCKET;
#  define IDME_CLOSESOCKET(s) ::closesocket(s)
#  define IDME_LAST_ERR()     ::WSAGetLastError()
#else
#  include <arpa/inet.h>
#  include <netdb.h>
#  include <netinet/in.h>
#  include <sys/socket.h>
#  include <sys/types.h>
#  include <unistd.h>
#  include <errno.h>
   using socket_t = int;
   inline constexpr socket_t kInvalidSocket = -1;
#  define IDME_CLOSESOCKET(s) ::close(s)
#  define IDME_LAST_ERR()     errno
#endif

namespace iplusplusdme {

namespace {

socket_t toNative(long long fd) { return static_cast<socket_t>(fd); }

std::string lastErrorMessage(const char* what) {
    std::string out = what;
    out += " (errno=";
    out += std::to_string(IDME_LAST_ERR());
    out += ")";
    return out;
}

#if defined(_WIN32)
struct WsaInit {
    WsaInit() {
        WSADATA d{};
        if (::WSAStartup(MAKEWORD(2, 2), &d) != 0) {
            throw SocketError("WSAStartup failed");
        }
    }
    ~WsaInit() { ::WSACleanup(); }
};
#endif

} // namespace

void initSockets() {
#if defined(_WIN32)
    static WsaInit g;
    (void)g;
#endif
}

// --------------------------- TcpSocket --------------------------------------

TcpSocket::TcpSocket(int fd) : fd_(fd) {}

TcpSocket::TcpSocket(TcpSocket&& other) noexcept
    : fd_(other.fd_), buffer_(std::move(other.buffer_)) {
    other.fd_ = -1;
}

TcpSocket& TcpSocket::operator=(TcpSocket&& other) noexcept {
    if (this != &other) {
        close();
        fd_       = other.fd_;
        buffer_   = std::move(other.buffer_);
        other.fd_ = -1;
    }
    return *this;
}

TcpSocket::~TcpSocket() { close(); }

bool TcpSocket::valid() const noexcept {
    return toNative(fd_) != kInvalidSocket && fd_ >= 0;
}

void TcpSocket::close() {
    if (toNative(fd_) != kInvalidSocket && fd_ >= 0) {
        IDME_CLOSESOCKET(toNative(fd_));
    }
    fd_ = -1;
    buffer_.clear();
}

void TcpSocket::shutdownBoth() {
    if (valid()) {
#if defined(_WIN32)
        ::shutdown(toNative(fd_), SD_BOTH);
#else
        ::shutdown(toNative(fd_), SHUT_RDWR);
#endif
    }
}

TcpSocket TcpSocket::connect(const std::string& host, std::uint16_t port) {
    initSockets();

    addrinfo hints{};
    hints.ai_family   = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;

    addrinfo* res = nullptr;
    const std::string svc = std::to_string(port);
    int rc = ::getaddrinfo(host.c_str(), svc.c_str(), &hints, &res);
    if (rc != 0 || !res) {
        throw SocketError(std::string("getaddrinfo failed for ") + host);
    }

    socket_t s = kInvalidSocket;
    for (auto* p = res; p != nullptr; p = p->ai_next) {
        s = ::socket(p->ai_family, p->ai_socktype, p->ai_protocol);
        if (s == kInvalidSocket) continue;
        if (::connect(s, p->ai_addr, static_cast<int>(p->ai_addrlen)) == 0) {
            break;
        }
        IDME_CLOSESOCKET(s);
        s = kInvalidSocket;
    }
    ::freeaddrinfo(res);
    if (s == kInvalidSocket) {
        throw SocketError(lastErrorMessage("connect failed"));
    }

    TcpSocket out;
    out.fd_ = static_cast<long long>(s);
    return out;
}

void TcpSocket::sendAll(std::string_view data) {
    if (!valid()) throw SocketError("send on closed socket");
    const char* p = data.data();
    std::size_t remaining = data.size();
    while (remaining > 0) {
#if defined(_WIN32)
        int n = ::send(toNative(fd_), p, static_cast<int>(remaining), 0);
#else
        ssize_t n = ::send(toNative(fd_), p, remaining, 0);
#endif
        if (n <= 0) throw SocketError(lastErrorMessage("send failed"));
        p         += n;
        remaining -= static_cast<std::size_t>(n);
    }
}

std::string TcpSocket::receiveLine() {
    if (!valid()) throw SocketError("recv on closed socket");

    // Try to satisfy from an earlier read first.
    auto findCRLF = [](std::string_view s) -> std::size_t {
        for (std::size_t i = 0; i + 1 < s.size(); ++i) {
            if (s[i] == kCR && s[i + 1] == kLF) return i;
        }
        return std::string::npos;
    };

    while (true) {
        auto pos = findCRLF(buffer_);
        if (pos != std::string::npos) {
            std::string line = buffer_.substr(0, pos);
            buffer_.erase(0, pos + 2);
            return line;
        }
        if (buffer_.size() > kMaxLineLength) {
            // Spec 6.2: max line length is 65536. Drop the connection.
            throw SocketError("incoming line exceeds 65536 chars");
        }

        char chunk[4096];
#if defined(_WIN32)
        int n = ::recv(toNative(fd_), chunk, sizeof(chunk), 0);
#else
        ssize_t n = ::recv(toNative(fd_), chunk, sizeof(chunk), 0);
#endif
        if (n == 0) {
            // Peer closed cleanly.
            throw SocketError("connection closed by peer");
        }
        if (n < 0) {
            throw SocketError(lastErrorMessage("recv failed"));
        }
        buffer_.append(chunk, static_cast<std::size_t>(n));
    }
}

// --------------------------- TcpListener ------------------------------------

TcpListener::TcpListener(TcpListener&& other) noexcept : fd_(other.fd_) {
    other.fd_ = -1;
}
TcpListener& TcpListener::operator=(TcpListener&& other) noexcept {
    if (this != &other) {
        close();
        fd_       = other.fd_;
        other.fd_ = -1;
    }
    return *this;
}
TcpListener::~TcpListener() { close(); }

bool TcpListener::valid() const noexcept {
    return toNative(fd_) != kInvalidSocket && fd_ >= 0;
}

void TcpListener::close() {
    if (toNative(fd_) != kInvalidSocket && fd_ >= 0) {
        IDME_CLOSESOCKET(toNative(fd_));
    }
    fd_ = -1;
}

TcpListener TcpListener::listen(std::uint16_t port, int backlog) {
    initSockets();

    socket_t s = ::socket(AF_INET, SOCK_STREAM, 0);
    if (s == kInvalidSocket) {
        throw SocketError(lastErrorMessage("socket failed"));
    }

    int yes = 1;
    ::setsockopt(s, SOL_SOCKET, SO_REUSEADDR,
                 reinterpret_cast<const char*>(&yes), sizeof(yes));

    sockaddr_in addr{};
    addr.sin_family      = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_ANY);
    addr.sin_port        = htons(port);
    if (::bind(s, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) != 0) {
        IDME_CLOSESOCKET(s);
        throw SocketError(lastErrorMessage("bind failed"));
    }
    if (::listen(s, backlog) != 0) {
        IDME_CLOSESOCKET(s);
        throw SocketError(lastErrorMessage("listen failed"));
    }

    TcpListener out;
    out.fd_ = static_cast<long long>(s);
    return out;
}

TcpSocket TcpListener::accept() {
    if (!valid()) throw SocketError("accept on closed listener");
    sockaddr_in caddr{};
#if defined(_WIN32)
    int clen = sizeof(caddr);
#else
    socklen_t clen = sizeof(caddr);
#endif
    socket_t cs = ::accept(toNative(fd_),
                           reinterpret_cast<sockaddr*>(&caddr), &clen);
    if (cs == kInvalidSocket) {
        throw SocketError(lastErrorMessage("accept failed"));
    }
    TcpSocket out;
    out.fd_ = static_cast<long long>(cs);
    return out;
}

} // namespace iplusplusdme
