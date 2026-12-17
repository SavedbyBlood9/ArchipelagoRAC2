// SPDX-License-Identifier: MIT
// The mod's Archipelago client (bridge.hpp). Only this thread touches the socket and the session;
// all OpenRAC SDK calls stay on the game thread.
#include "bridge.hpp"

#include <chrono>
#include <cstdio>
#include <random>
#include "session.hpp"
#include "websocket.hpp"

namespace rac2ap {
using json = nlohmann::json;
namespace {
constexpr int kConnectMs = 10000;
constexpr int kRetryMs = 3000;
constexpr std::size_t kMaxEvents = 256;

std::string text(const json& value) { return value.dump(-1, ' ', false, json::error_handler_t::replace); }
}  // namespace

std::string random_uuid() {
    std::random_device device;
    std::mt19937_64 random((std::uint64_t(device()) << 32) ^ device());
    unsigned char b[16];
    for (auto& byte : b) byte = static_cast<unsigned char>(random());
    b[6] = static_cast<unsigned char>((b[6] & 0x0F) | 0x40);
    b[8] = static_cast<unsigned char>((b[8] & 0x3F) | 0x80);
    char out[37];
    std::snprintf(out, sizeof out, "%02x%02x%02x%02x-%02x%02x-%02x%02x-%02x%02x-%02x%02x%02x%02x%02x%02x", b[0], b[1],
                  b[2], b[3], b[4], b[5], b[6], b[7], b[8], b[9], b[10], b[11], b[12], b[13], b[14], b[15]);
    return out;
}

Bridge::~Bridge() { stop(); }

void Bridge::start(std::string server, std::string slot, std::string password) {
    stop();
    running_ = true;
    thread_ = std::thread([this, server = std::move(server), slot = std::move(slot), password = std::move(password)] {
        run(server, slot, password);
    });
}

void Bridge::stop() {
    running_ = false;
    wake_.notify_all();
    if (thread_.joinable()) thread_.join();
    std::lock_guard<std::mutex> guard(mutex_);
    events_.clear();
}

json Bridge::snapshot() {
    std::lock_guard<std::mutex> guard(mutex_);
    return state_;
}

bool Bridge::send(const json& event) {
    std::lock_guard<std::mutex> guard(mutex_);
    if (events_.size() >= kMaxEvents) return false;
    events_.push_back(event);
    return true;
}

bool Bridge::pause(int ms) {
    std::unique_lock<std::mutex> lock(mutex_);
    wake_.wait_for(lock, std::chrono::milliseconds(ms), [this] { return !running_; });
    events_.clear();  // what the game did meanwhile comes again from its save once connected
    return running_;
}

void Bridge::run(std::string server, std::string slot, std::string password) {
    Session session(slot, password, random_uuid());
    unsigned shown = ~0u;
    auto publish = [&] {
        if (session.version() == shown) return;
        shown = session.version();
        json state = session.snapshot();
        std::lock_guard<std::mutex> guard(mutex_);
        state_ = std::move(state);
    };
    ws::Target target;
    std::string error;
    if (!ws::parse_target(server, target, error)) {
        session.set_error(error);
        session.disconnect();
        publish();
        return;
    }
    ws::Client client(&running_);
    while (running_ && !session.refused()) {
        session.disconnect();
        publish();
        bool open = false;
        for (const bool tls : {true, false}) {
            if (!running_ || (tls ? !target.try_tls : !target.try_plain)) continue;
            std::string why;
            open = client.open(target.host, target.port, tls, kConnectMs, why);
            if (open) break;
            if (!why.empty()) error = why;
        }
        if (!open) {
            if (!running_) break;
            session.set_error("Could not reach " + target.host + ": " + error);
            session.disconnect();
            publish();
            if (!pause(kRetryMs)) break;
            continue;
        }
        {
            std::lock_guard<std::mutex> guard(mutex_);
            events_.clear();
        }
        bool alive = true;
        while (running_ && alive && !session.refused()) {
            std::deque<json> events;
            {
                std::lock_guard<std::mutex> guard(mutex_);
                events.swap(events_);
            }
            for (const json& event : events) {
                try {
                    for (const json& packet : session.game_event(event))
                        alive = alive && client.send_text(text(json::array({packet})));
                } catch (const std::exception&) {
                    // A malformed event is dropped; the game sends its checks again from its save.
                }
            }
            std::string message;
            const int got = alive ? client.receive(message, 50) : -1;
            if (got < 0) {
                if (running_) session.set_error("The connection to the server was lost; reconnecting");
                alive = false;
            } else if (got > 0) {
                const json packets = json::parse(message, nullptr, false);
                if (!packets.is_array()) {
                    session.set_error("The server sent something that is not Archipelago packets");
                    alive = false;
                }
                for (const json& packet : packets.is_array() ? packets : json::array()) {
                    const auto answer = session.receive(packet);
                    if (!answer.empty()) alive = alive && client.send_text(text(json(answer)));
                    if (session.refused() || !alive) break;
                }
            }
            publish();
        }
        client.close();
        session.disconnect();
        publish();
        if (session.refused() || !pause(kRetryMs)) break;
    }
    publish();
}
}  // namespace rac2ap
