// SPDX-License-Identifier: MIT
// The mod's Archipelago client: a thread that keeps a WebSocket to the room's server and runs the
// session (session.hpp). The game thread only reads snapshot() and hands events to send().
#pragma once
#include <atomic>
#include <condition_variable>
#include <deque>
#include <mutex>
#include <string>
#include <thread>
#include "json.hpp"

namespace rac2ap {
class Bridge {
public:
    ~Bridge();
    // Connects to server ("host:port", or with ws:// or wss://) as slot, and keeps reconnecting
    // until stop() or the server refuses the slot.
    void start(std::string server, std::string slot, std::string password);
    void stop();
    // The session's state for the game (null before start()).
    nlohmann::json snapshot();
    // An event from the game; false when the queue is full.
    bool send(const nlohmann::json& event);

private:
    void run(std::string server, std::string slot, std::string password);
    bool pause(int ms);  // false when stopping
    std::atomic<bool> running_{false};
    std::thread thread_;
    std::mutex mutex_;
    std::condition_variable wake_;
    nlohmann::json state_;
    std::deque<nlohmann::json> events_;
};

// A random UUID (version 4) for the Connect packet.
std::string random_uuid();
}
