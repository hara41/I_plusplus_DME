// SPDX-License-Identifier: MIT
// I++ DME server framework.
//
// Server owns the listening socket, handles per-client sessions in their own
// threads, and dispatches each Command to a registered MethodHandler. The
// transaction lifecycle (Ack -> Data -> Done | Error) is handled here so
// concrete implementations only need to fill in business logic.
//
// For a runnable simulator with built-in CartCMM/ToolChanger state, see
// Simulator.hpp (which derives from Server and registers handlers in its
// constructor).
#pragma once

#include "Errors.hpp"
#include "Message.hpp"
#include "TcpConnection.hpp"

#include <atomic>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

namespace iplusplusdme {

class Session; // forward

/// Helper passed to handlers for emitting response lines.
class TransactionContext {
public:
    TransactionContext(Session& s, const Tag& t) : session_(s), tag_(t) {}

    /// Push a Data line "<tag> # X(...), Y(...), ..."
    void sendData(const std::vector<Property>& props);

    /// Push a Data line in Method form: "<tag> # MethodName(arg1, arg2, ...)"
    /// Use this when the response needs string arguments (e.g. GetErrorInfo).
    void sendDataMethod(const Method& m);

    /// Equivalent of `tag ! Error(...)`. Does NOT send Done; the framework
    /// will emit Done after the handler returns.
    void sendError(const ErrorInfo& e);

    /// Convenience: build an ErrorInfo from a predefined code (spec 8.2)
    /// and the calling method name, then send it.
    void sendError(std::uint16_t code, std::string methodName,
                   std::string customText = {});

    [[nodiscard]] const Tag& tag() const { return tag_; }

private:
    Session& session_;
    Tag      tag_;
};

/// A method handler implements one Command name (e.g. "Home", "GoTo").
/// Throwing from a handler is treated as ErrorProcessingMethod (0511).
using MethodHandler = std::function<void(TransactionContext&,
                                         const Method& /* incoming */)>;

class Server {
public:
    Server();
    virtual ~Server();
    Server(const Server&)            = delete;
    Server& operator=(const Server&) = delete;

    /// Register a handler for `name`. Replaces any existing one.
    void registerHandler(std::string name, MethodHandler h);

    /// Bind, listen, and start an accept loop on a new thread.
    void start(std::uint16_t port = kApplicationPort);

    /// Stop accepting new connections and ask all active sessions to end.
    void stop();

    [[nodiscard]] bool isRunning() const { return running_.load(); }

private:
    friend class Session;
    void acceptLoop();
    MethodHandler findHandler(const std::string& name) const;

    TcpListener                                       listener_;
    std::thread                                       acceptThread_;
    std::atomic<bool>                                 running_{false};

    mutable std::mutex                                handlersMu_;
    std::unordered_map<std::string, MethodHandler>    handlers_;

    std::mutex                                        sessionsMu_;
    std::vector<std::shared_ptr<Session>>             sessions_;
};

/// Per-connection state. One Session lives for the life of a TCP
/// connection; commands run sequentially on the session's reader thread,
/// which mirrors the spec's "in-order ack/done" guarantee for non-overlapped
/// transactions and is sufficient for the reference simulator.
class Session : public std::enable_shared_from_this<Session> {
public:
    Session(Server& srv, TcpSocket sock);
    ~Session();

    void start();
    void stop();

    /// Thread-safe: send a raw line (CRLF appended automatically).
    void writeLine(const std::string& line);

    /// True between StartSession() and EndSession(). Some commands are
    /// rejected by the framework outside a session (spec 6.3.1).
    [[nodiscard]] bool inSession() const { return inSession_.load(); }
    void setInSession(bool v) { inSession_.store(v); }

    [[nodiscard]] Server& server() { return server_; }

private:
    void readerLoop();
    void processLine(const std::string& line);
    void respondAck(const Tag& t);
    void respondDone(const Tag& t);
    void respondError(const Tag& t, const ErrorInfo& e);

    Server&            server_;
    TcpSocket          socket_;
    std::thread        thread_;
    std::atomic<bool>  stopFlag_{false};
    std::atomic<bool>  inSession_{false};
    std::mutex         writeMu_;
};

} // namespace iplusplusdme
