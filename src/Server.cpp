// SPDX-License-Identifier: MIT
#include "iplusplusdme/Server.hpp"
#include "iplusplusdme/Formatter.hpp"
#include "iplusplusdme/Parser.hpp"

#include <iostream>
#include <utility>

namespace iplusplusdme {

// ---------------- TransactionContext ----------------------------------------

void TransactionContext::sendData(const std::vector<Property>& props) {
    session_.writeLine(Formatter::formatData(tag_, props));
}

void TransactionContext::sendDataMethod(const Method& m) {
    std::string out = Formatter::formatTag(tag_);
    out += " # ";
    out += Formatter::formatMethod(m);
    session_.writeLine(out);
}

void TransactionContext::sendError(const ErrorInfo& e) {
    session_.writeLine(Formatter::formatError(tag_, e));
}

void TransactionContext::sendError(std::uint16_t code,
                                   std::string methodName,
                                   std::string customText) {
    ErrorInfo e;
    e.code     = code;
    e.severity = defaultSeverity(code);
    e.method   = std::move(methodName);
    e.text     = customText.empty() ? std::string(errorText(code))
                                    : std::move(customText);
    sendError(e);
}

// ---------------- Server ----------------------------------------------------

Server::Server()  = default;
Server::~Server() { stop(); }

void Server::registerHandler(std::string name, MethodHandler h) {
    std::lock_guard<std::mutex> lk(handlersMu_);
    handlers_[std::move(name)] = std::move(h);
}

MethodHandler Server::findHandler(const std::string& name) const {
    std::lock_guard<std::mutex> lk(handlersMu_);
    auto it = handlers_.find(name);
    if (it == handlers_.end()) return nullptr;
    return it->second;
}

void Server::start(std::uint16_t port) {
    if (running_.exchange(true)) return;
    listener_     = TcpListener::listen(port);
    acceptThread_ = std::thread([this] { acceptLoop(); });
}

void Server::stop() {
    if (!running_.exchange(false)) return;
    listener_.close();
    if (acceptThread_.joinable()) acceptThread_.join();

    std::vector<std::shared_ptr<Session>> snapshot;
    {
        std::lock_guard<std::mutex> lk(sessionsMu_);
        snapshot.swap(sessions_);
    }
    for (auto& s : snapshot) s->stop();
}

void Server::acceptLoop() {
    while (running_.load()) {
        TcpSocket sock;
        try {
            sock = listener_.accept();
        } catch (const SocketError&) {
            break; // listener closed
        }
        auto sess = std::make_shared<Session>(*this, std::move(sock));
        {
            std::lock_guard<std::mutex> lk(sessionsMu_);
            sessions_.push_back(sess);
        }
        sess->start();
    }
}

// ---------------- Session ---------------------------------------------------

Session::Session(Server& srv, TcpSocket sock)
    : server_(srv), socket_(std::move(sock)) {}

Session::~Session() { stop(); }

void Session::start() {
    auto self = shared_from_this();
    thread_ = std::thread([self] { self->readerLoop(); });
}

void Session::stop() {
    if (stopFlag_.exchange(true)) return;
    socket_.shutdownBoth();
    if (thread_.joinable() && std::this_thread::get_id() != thread_.get_id()) {
        thread_.join();
    } else if (thread_.joinable()) {
        thread_.detach();
    }
}

void Session::writeLine(const std::string& line) {
    std::lock_guard<std::mutex> lk(writeMu_);
    try {
        socket_.sendAll(line);
        socket_.sendAll(kLineTerminator);
    } catch (const SocketError&) {
        stopFlag_.store(true);
    }
}

void Session::respondAck(const Tag& t)  { writeLine(Formatter::formatAck(t)); }
void Session::respondDone(const Tag& t) { writeLine(Formatter::formatDone(t)); }
void Session::respondError(const Tag& t, const ErrorInfo& e) {
    writeLine(Formatter::formatError(t, e));
}

void Session::readerLoop() {
    while (!stopFlag_.load()) {
        std::string line;
        try {
            line = socket_.receiveLine();
        } catch (const SocketError&) {
            break;
        }
        try {
            processLine(line);
        } catch (const std::exception& ex) {
            // Handlers themselves should never throw, but if they do we
            // emit a generic ErrorProcessingMethod (0511).
            ErrorInfo e;
            e.severity = Severity::UserErr;
            e.code     = error_codes::ErrorProcessingMethod;
            e.method   = "Server";
            e.text     = std::string(errorText(error_codes::ErrorProcessingMethod));
            // Use ETag0 since we lack an outer command tag here.
            writeLine(Formatter::formatError(Tag::unsolicitedEvent(), e));
            (void)ex;
        }
    }
}

void Session::processLine(const std::string& line) {
    Command cmd;
    try {
        cmd = Parser::parseCommandLine(line);
    } catch (const ParseError& pe) {
        // We don't have a valid client tag - report on E0000.
        ErrorInfo e;
        e.severity = defaultSeverity(pe.code());
        e.code     = pe.code();
        e.method   = "Parser";
        e.text     = std::string(errorText(pe.code()));
        if (e.text.empty()) e.text = pe.what();
        writeLine(Formatter::formatError(Tag::unsolicitedEvent(), e));
        return;
    }

    // Spec 6.3.1: outside a session, only StartSession/EndSession are valid.
    const bool isSessionMgmt = cmd.method.name == "StartSession" ||
                               cmd.method.name == "EndSession";
    if (!inSession_.load() && !isSessionMgmt) {
        respondAck(cmd.tag);
        ErrorInfo e;
        e.severity = Severity::UserErr;
        e.code     = error_codes::ProtocolError;
        e.method   = cmd.method.name;
        e.text     = std::string(errorText(error_codes::ProtocolError));
        respondError(cmd.tag, e);
        respondDone(cmd.tag);
        return;
    }

    auto handler = server_.findHandler(cmd.method.name);
    if (!handler) {
        respondAck(cmd.tag);
        ErrorInfo e;
        e.severity = Severity::UserErr;
        e.code     = error_codes::UnsupportedCommand;
        e.method   = cmd.method.name;
        e.text     = std::string(errorText(error_codes::UnsupportedCommand));
        respondError(cmd.tag, e);
        respondDone(cmd.tag);
        return;
    }

    // Per spec 6.2.3: Ack first, then any Data/Error, then Done.
    respondAck(cmd.tag);
    TransactionContext ctx(*this, cmd.tag);
    try {
        handler(ctx, cmd.method);
    } catch (const std::exception& ex) {
        ErrorInfo e;
        e.severity = Severity::UserErr;
        e.code     = error_codes::ErrorProcessingMethod;
        e.method   = cmd.method.name;
        e.text     = ex.what();
        respondError(cmd.tag, e);
    }
    respondDone(cmd.tag);

    // Session-management toggle (spec 6.3.1). We toggle AFTER the handler
    // and Done so that any error inside the handler still aborts cleanly.
    if (cmd.method.name == "StartSession") {
        inSession_.store(true);
    } else if (cmd.method.name == "EndSession") {
        inSession_.store(false);
    }
}

} // namespace iplusplusdme
