// SPDX-License-Identifier: MIT
// Simple REPL client for the I++ DME server. Type a Method (e.g. "Home()",
// "GoTo(X(100), Y(50))") and the client wraps it with a CommandTag, sends
// it, and prints the resulting Ack/Data/Done/Error timeline.
#include "iplusplusdme/Client.hpp"
#include "iplusplusdme/Formatter.hpp"
#include "iplusplusdme/Parser.hpp"

#include <cstdio>
#include <iostream>
#include <string>

namespace ip = iplusplusdme;

static void printResult(const ip::TransactionResult& r) {
    std::cout << "[" << r.tag.toString() << "] ";
    if (r.success) {
        std::cout << "OK";
        for (const auto& d : r.data) {
            std::cout << "\n  data: ";
            for (std::size_t i = 0; i < d.properties.size(); ++i) {
                if (i) std::cout << ", ";
                std::cout << ip::Formatter::formatProperty(d.properties[i]);
            }
        }
    } else {
        std::cout << "ERROR " << r.error.code << " "
                  << r.error.method << ": " << r.error.text;
    }
    std::cout << '\n';
}

int main(int argc, char** argv) {
    std::string host = "127.0.0.1";
    std::uint16_t port = ip::kApplicationPort;
    for (int i = 1; i + 1 < argc; ++i) {
        std::string a = argv[i];
        if      (a == "--host") host = argv[++i];
        else if (a == "--port") port = static_cast<std::uint16_t>(std::atoi(argv[++i]));
    }

    ip::Client client;
    try {
        client.connect(host, port);
    } catch (const std::exception& e) {
        std::fprintf(stderr, "Cannot connect to %s:%u : %s\n",
                     host.c_str(), port, e.what());
        return 1;
    }
    std::cout << "Connected to " << host << ':' << port << '\n';
    std::cout << "Sending StartSession()...\n";
    printResult(client.send(ip::Method{"StartSession", {}}));

    std::cout << "\nEnter Methods (e.g. \"Home()\", \"GoTo(X(100),Y(50))\").\n"
              << "Type 'quit' to exit.\n";

    std::string line;
    while (std::getline(std::cin, line)) {
        if (line.empty()) continue;
        if (line == "quit" || line == "exit") break;

        // Borrow the parser by feeding a fake CommandTag prefix.
        try {
            const std::string fake = "00001 " + line;
            auto cmd = ip::Parser::parseCommandLine(fake);
            auto res = client.send(cmd.method);
            printResult(res);
        } catch (const ip::ParseError& pe) {
            std::cerr << "parse error " << pe.code() << ": " << pe.what() << '\n';
        } catch (const std::exception& e) {
            std::cerr << "error: " << e.what() << '\n';
        }
    }

    std::cout << "Sending EndSession()...\n";
    try {
        printResult(client.send(ip::Method{"EndSession", {}}));
    } catch (...) {}
    client.disconnect();
    return 0;
}
