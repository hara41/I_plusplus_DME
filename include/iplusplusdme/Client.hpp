// SPDX-License-Identifier: MIT
// I++ DME client (spec sections 6.2.3 - 6.2.4).
//
// Concurrency model
//  -----------------
//   * Calls are sent on the caller's thread; one background thread reads
//     responses and dispatches them by tag.
//   * Each transaction (Ack -> [Data...] -> Done | Error) is wrapped in a
//     std::future<TransactionResult>.
//   * Daemon (event) replies are forwarded via a user-supplied callback.
//   * Per spec 6.2.3: "A client can start a new transaction only after
//     having received an Ack of the previous transaction (except
//     StartSession()) from the server" - we honour this by waiting for the
//     Ack before send() returns when the user calls send(), and offering
//     sendOverlapped() for the explicit overlapped form.
//
// This file intentionally keeps the surface small - convenience wrappers
// for individual commands (Home, GoTo, PtMeas, ...) belong in higher
// layers that build the Method object using the AST in Message.hpp.
#pragma once

#include "Message.hpp"
#include "TcpConnection.hpp"

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <functional>
#include <future>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

namespace iplusplusdme {

/// All Data + the terminal Done/Error for one transaction.
struct TransactionResult {
    Tag                          tag;
    std::vector<DataResponse>    data;       // 0..n data lines
    bool                         success = true; // false iff terminated by Error
    ErrorInfo                    error;          // valid iff !success
};

/// Callback invoked from the I/O thread for each event-tag response.
/// Implementations should be cheap and non-blocking (post to a queue, etc.).
using EventCallback = std::function<void(const Response&)>;

/// Callback for unsolicited E0000 responses (errors and other notifications).
using UnsolicitedCallback = std::function<void(const Response&)>;

class Client {
public:
    Client();
    ~Client();
    Client(const Client&)            = delete;
    Client& operator=(const Client&) = delete;

    /// Connect to the application port (default 1294).
    void connect(const std::string& host, std::uint16_t port = kApplicationPort);

    /// Close the TCP connection. Pending futures will resolve with an error.
    void disconnect();

    [[nodiscard]] bool isConnected() const { return connected_.load(); }

    // --- Transaction submission --------------------------------------------

    /// Send a Method using the next free CommandTag. Blocks until the
    /// terminal Done/Error arrives. Throws SocketError if the connection
    /// drops mid-transaction.
    TransactionResult send(const Method& method);

    /// Submit a Method without waiting; the future resolves when Done/Error
    /// arrives. Useful to overlap transactions per spec 6.2.3.
    std::future<TransactionResult> sendAsync(const Method& method);

    /// Send a Fast-Queue / Event command (the method name conventionally
    /// ends with 'E' per spec 6.2.1) using a freshly allocated EventTag.
    /// Returns the EventTag so the caller can later StopDaemon(EventTag) it.
    /// `cb` will be invoked for every Data line received under that tag.
    Tag startDaemon(const Method& method, EventCallback cb);

    /// Stop forwarding callbacks for `eventTag`. The actual StopDaemon()
    /// command is the caller's responsibility (spec 6.3.1.3).
    void unregisterDaemon(const Tag& eventTag);

    /// Set a sink for unsolicited E0000 lines.
    void setUnsolicitedHandler(UnsolicitedCallback cb);

private:
    // I/O loop running on rxThread_.
    void readerLoop();

    // Acquire the next CommandTag (1..99999 wrap-around).
    Tag nextCommandTag();
    Tag nextEventTag();

    void writeLine(const std::string& line);

    struct Pending {
        Tag                                       tag;
        std::vector<DataResponse>                 data;
        std::promise<TransactionResult>           done;
        bool                                      ackReceived = false;
    };

    TcpSocket                                       socket_;
    std::thread                                     rxThread_;
    std::atomic<bool>                               connected_{false};
    std::atomic<bool>                               stopFlag_{false};

    std::mutex                                      writeMu_;

    std::mutex                                      mapsMu_;
    std::unordered_map<std::string,
                       std::shared_ptr<Pending>>    pending_;     // by tag string
    std::unordered_map<std::string,
                       EventCallback>               daemons_;     // by event tag string
    UnsolicitedCallback                             onUnsolicited_;

    std::atomic<std::uint32_t>                      nextCmdTag_{1};
    std::atomic<std::uint32_t>                      nextEvtTag_{1};
};

} // namespace iplusplusdme
