// SPDX-License-Identifier: MIT
// Run a reference I++ DME simulator on port 1294 (override with --port).
// Ctrl+C to terminate.
#include "iplusplusdme/Simulator.hpp"

#include <atomic>
#include <chrono>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <iostream>
#include <string>
#include <thread>

namespace {
std::atomic<bool> g_stop{false};
}

extern "C" void onSignal(int) { g_stop.store(true); }

int main(int argc, char** argv) {
    std::uint16_t port = iplusplusdme::kApplicationPort;
    for (int i = 1; i + 1 < argc; ++i) {
        if (std::string(argv[i]) == "--port") {
            port = static_cast<std::uint16_t>(std::atoi(argv[i + 1]));
            ++i;
        }
    }

    std::signal(SIGINT,  onSignal);
    std::signal(SIGTERM, onSignal);

    iplusplusdme::Simulator sim;
    try {
        sim.start(port);
    } catch (const std::exception& e) {
        std::fprintf(stderr, "Failed to start simulator on port %u: %s\n",
                     port, e.what());
        return 1;
    }
    std::cout << "I++ DME simulator listening on port " << port
              << " (Ctrl+C to stop)\n";

    while (!g_stop.load()) {
        std::this_thread::sleep_for(std::chrono::milliseconds(200));
    }

    std::cout << "Stopping simulator...\n";
    sim.stop();
    return 0;
}
