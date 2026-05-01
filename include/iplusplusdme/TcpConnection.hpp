// SPDX-License-Identifier: MIT
// Minimal cross-platform TCP socket wrapper for I++ DME (spec 9.2 - 9.3).
//
// Rationale: spec 9 only mandates that the server LISTENs on port 1294 in
// "listen mode" after power-up and that the protocol is transported over
// raw TCP/IP with CRLF-terminated ASCII lines. We therefore expose a tiny,
// blocking, line-oriented wrapper rather than pulling in Boost.Asio.
//
// Both Linux/macOS and Windows are supported. Higher-level concurrency
// (overlapped transactions, fast queue, daemons) lives in Client / Server.
#pragma once

#include <cstdint>
#include <stdexcept>
#include <string>
#include <string_view>

namespace iplusplusdme {

class SocketError : public std::runtime_error {
public:
    explicit SocketError(const std::string& what)
        : std::runtime_error(what) {}
};

/// RAII handle around a connected TCP socket. All read/write operations are
/// blocking; for cancellation use shutdown() from another thread.
class TcpSocket {
public:
    TcpSocket() = default;
    explicit TcpSocket(int /*native*/ fd);     // takes ownership

    TcpSocket(const TcpSocket&)            = delete;
    TcpSocket& operator=(const TcpSocket&) = delete;
    TcpSocket(TcpSocket&& other) noexcept;
    TcpSocket& operator=(TcpSocket&& other) noexcept;
    ~TcpSocket();

    /// Connect to "host:port". Throws SocketError on failure.
    static TcpSocket connect(const std::string& host, std::uint16_t port);

    /// Send all bytes (loops on partial writes). Throws on failure.
    void sendAll(std::string_view data);

    /// Read one CRLF-terminated line (terminator is stripped from the
    /// returned string). Returns std::nullopt-equivalent: throws SocketError
    /// when the peer closes the connection cleanly mid-line; returns empty
    /// string only if the peer sends "\r\n" with nothing in front.
    std::string receiveLine();

    /// Half-close (shutdown for both directions). Safe to call from another
    /// thread to break a blocked receiveLine().
    void shutdownBoth();

    /// Close the socket if open.
    void close();

    [[nodiscard]] bool valid() const noexcept;

private:
    friend class TcpListener;
    long long fd_ = -1;          // SOCKET on Windows, int on POSIX; widened
    std::string buffer_;         // pending bytes after the last received line
};

/// RAII listening socket. accept() returns a connected TcpSocket.
class TcpListener {
public:
    TcpListener() = default;

    /// Bind+listen on `port`. backlog defaults to 4 (DME servers don't need
    /// many simultaneous clients in practice, but the listener can still
    /// queue connections until EndSession() per spec 9.4).
    static TcpListener listen(std::uint16_t port, int backlog = 4);

    TcpListener(const TcpListener&)            = delete;
    TcpListener& operator=(const TcpListener&) = delete;
    TcpListener(TcpListener&& other) noexcept;
    TcpListener& operator=(TcpListener&& other) noexcept;
    ~TcpListener();

    /// Block until a client connects. Throws on failure or if close() was
    /// called from another thread.
    TcpSocket accept();

    void close();
    [[nodiscard]] bool valid() const noexcept;

private:
    long long fd_ = -1;
};

/// Initialise platform sockets (Winsock startup). Idempotent. The dtor of
/// the static instance will call WSACleanup on Windows.
void initSockets();

} // namespace iplusplusdme
