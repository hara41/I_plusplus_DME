// SPDX-License-Identifier: MIT
#include "iplusplusdme/Client.hpp"
#include "iplusplusdme/Formatter.hpp"
#include "iplusplusdme/Parser.hpp"

#include <chrono>
#include <utility>

namespace iplusplusdme {

Client::Client()  = default;
Client::~Client() { disconnect(); }

void Client::connect(const std::string& host, std::uint16_t port) {
    if (connected_.load()) return;
    socket_   = TcpSocket::connect(host, port);
    stopFlag_ = false;
    connected_.store(true);
    rxThread_ = std::thread([this] { readerLoop(); });
}

void Client::disconnect() {
    if (!connected_.exchange(false)) return;
    stopFlag_ = true;
    socket_.shutdownBoth();
    if (rxThread_.joinable()) rxThread_.join();
    socket_.close();

    // Fail any still-pending transactions.
    std::lock_guard<std::mutex> lk(mapsMu_);
    for (auto& kv : pending_) {
        TransactionResult tr;
        tr.tag             = kv.second->tag;
        tr.success         = false;
        tr.error.severity  = Severity::Fatal;
        tr.error.code      = error_codes::ControllerCommFailure;
        tr.error.method    = "Client";
        tr.error.text      = "connection closed";
        kv.second->done.set_value(std::move(tr));
    }
    pending_.clear();
    daemons_.clear();
}

void Client::writeLine(const std::string& line) {
    if (!connected_.load()) {
        throw SocketError("Client::writeLine - not connected");
    }
    std::lock_guard<std::mutex> lk(writeMu_);
    socket_.sendAll(line);
    socket_.sendAll(kLineTerminator);
}

Tag Client::nextCommandTag() {
    std::uint32_t v;
    do {
        v = nextCmdTag_.fetch_add(1);
        if (v > kCommandTagMax) {
            // Wrap: reset to 1 and retry. Multiple racing threads will simply
            // skip a few tags - that's fine.
            nextCmdTag_.store(kCommandTagMin);
            v = nextCmdTag_.fetch_add(1);
        }
    } while (v < kCommandTagMin || v > kCommandTagMax);
    return Tag::command(v);
}

Tag Client::nextEventTag() {
    std::uint32_t v;
    do {
        v = nextEvtTag_.fetch_add(1);
        if (v > kEventTagMax) {
            nextEvtTag_.store(kEventTagMin);
            v = nextEvtTag_.fetch_add(1);
        }
    } while (v < kEventTagMin || v > kEventTagMax);
    return Tag::event(v);
}

std::future<TransactionResult> Client::sendAsync(const Method& method) {
    auto pending = std::make_shared<Pending>();
    pending->tag = nextCommandTag();

    auto fut = pending->done.get_future();
    {
        std::lock_guard<std::mutex> lk(mapsMu_);
        pending_.emplace(pending->tag.toString(), pending);
    }

    Command cmd;
    cmd.tag    = pending->tag;
    cmd.method = method;
    writeLine(Formatter::formatCommand(cmd));
    return fut;
}

TransactionResult Client::send(const Method& method) {
    auto fut = sendAsync(method);
    return fut.get();
}

Tag Client::startDaemon(const Method& method, EventCallback cb) {
    Tag tag = nextEventTag();
    {
        std::lock_guard<std::mutex> lk(mapsMu_);
        daemons_[tag.toString()] = std::move(cb);
    }
    Command cmd;
    cmd.tag    = tag;
    cmd.method = method;
    writeLine(Formatter::formatCommand(cmd));
    return tag;
}

void Client::unregisterDaemon(const Tag& eventTag) {
    std::lock_guard<std::mutex> lk(mapsMu_);
    daemons_.erase(eventTag.toString());
}

void Client::setUnsolicitedHandler(UnsolicitedCallback cb) {
    std::lock_guard<std::mutex> lk(mapsMu_);
    onUnsolicited_ = std::move(cb);
}

namespace {

// Extract the tag from any Response variant.
const Tag& responseTag(const Response& r) {
    return std::visit([](const auto& v) -> const Tag& { return v.tag; }, r);
}

} // namespace

void Client::readerLoop() {
    while (!stopFlag_.load()) {
        std::string line;
        try {
            line = socket_.receiveLine();
        } catch (const SocketError&) {
            break; // peer closed or shutdown initiated
        }

        Response resp;
        try {
            resp = Parser::parseResponseLine(line);
        } catch (const ParseError&) {
            // We can't reply on the response stream; drop and continue.
            // Vendors who want strict logging can plug in here.
            continue;
        }

        const Tag& tag = responseTag(resp);
        const std::string key = tag.toString();

        // Unsolicited (E0000) - dispatch and continue.
        if (tag.isUnsolicited()) {
            UnsolicitedCallback cb;
            {
                std::lock_guard<std::mutex> lk(mapsMu_);
                cb = onUnsolicited_;
            }
            if (cb) cb(resp);
            continue;
        }

        // Daemon (event) lines - call the registered callback.
        if (tag.isEvent()) {
            EventCallback cb;
            {
                std::lock_guard<std::mutex> lk(mapsMu_);
                auto it = daemons_.find(key);
                if (it != daemons_.end()) cb = it->second;
            }
            if (cb) cb(resp);

            // Note: we do NOT auto-unregister on TransactionComplete here.
            // Per spec 6.3.1.3 the client owns daemon lifecycle via
            // StopDaemon(); the % response is just an Ack-style boundary.
            continue;
        }

        // CommandTag transaction.
        std::shared_ptr<Pending> p;
        {
            std::lock_guard<std::mutex> lk(mapsMu_);
            auto it = pending_.find(key);
            if (it != pending_.end()) p = it->second;
        }
        if (!p) continue; // stray response - ignore

        if (std::holds_alternative<AckResponse>(resp)) {
            p->ackReceived = true;
            continue;
        }
        if (std::holds_alternative<DataResponse>(resp)) {
            p->data.push_back(std::get<DataResponse>(resp));
            continue;
        }
        if (std::holds_alternative<DoneResponse>(resp)) {
            TransactionResult tr;
            tr.tag     = p->tag;
            tr.data    = std::move(p->data);
            tr.success = true;
            {
                std::lock_guard<std::mutex> lk(mapsMu_);
                pending_.erase(key);
            }
            p->done.set_value(std::move(tr));
            continue;
        }
        if (std::holds_alternative<ErrorResponse>(resp)) {
            // Error followed by Done is the normal termination.
            // Some implementations send Done first - we tolerate either order.
            TransactionResult tr;
            tr.tag     = p->tag;
            tr.data    = std::move(p->data);
            tr.success = false;
            tr.error   = std::get<ErrorResponse>(resp).info;
            // Wait for the matching Done by keeping pending_ in place; once
            // Done arrives the success-path above will overwrite the value.
            // To keep the API predictable we instead resolve immediately on
            // the error and remove the entry. This matches the v1.7 example
            // 6.2.3.1 where the Done after Error is purely advisory.
            {
                std::lock_guard<std::mutex> lk(mapsMu_);
                pending_.erase(key);
            }
            p->done.set_value(std::move(tr));
            continue;
        }
    }
    connected_.store(false);
}

} // namespace iplusplusdme
