// SPDX-License-Identifier: MIT
// The WebSocket client (RFC 6455) the bridge talks to Archipelago with: the opening handshake,
// masked text messages out, whole text messages in, pings answered. No extensions are asked for,
// so the server sends plain frames. The frame functions are apart so the tests can feed bytes.
#pragma once
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <random>
#include <string>
#include "stream.hpp"

namespace rac2ap::ws {
enum Opcode : std::uint8_t { kContinuation = 0, kText = 1, kBinary = 2, kClose = 8, kPing = 9, kPong = 10 };

// The largest message taken: a room's DataPackage with many games is several megabytes.
constexpr std::size_t kMaxMessage = 64u * 1024 * 1024;

// One client frame, final and masked with mask.
std::string frame(Opcode op, const std::string& payload, const std::uint8_t mask[4]);

// Takes one whole frame off the front of buffer: 1 with its opcode, FIN and (unmasked) payload,
// 0 when buffer does not hold a whole frame yet, -1 when the frame is past kMaxMessage.
int unframe(std::string& buffer, Opcode& op, bool& fin, std::string& payload);

// The Sec-WebSocket-Accept a server must answer key with.
std::string accept_key(const std::string& key);

// "host:port", "ws://host:port" or "wss://host:port" (a path or trailing "/" ignored, IPv6 in
// brackets). With no scheme, TLS is tried first and then plain, as Archipelago's clients do.
struct Target {
    std::string host;
    int port = 38281;
    bool try_tls = true;
    bool try_plain = true;
};
bool parse_target(const std::string& text, Target& target, std::string& error);

class Client {
public:
    // running: the bridge's flag; the client's waits stop once it turns false.
    explicit Client(const std::atomic<bool>* running = nullptr);
    bool open(const std::string& host, int port, bool tls, int timeout_ms, std::string& error);
    void close();
    bool is_open() const { return stream_.is_open(); }
    bool send_text(const std::string& text);
    // The next whole text message: 1 and its text, 0 when none came within timeout_ms, -1 when
    // the connection closed or broke.
    int receive(std::string& text, int timeout_ms);

private:
    bool send_frame(Opcode op, const std::string& payload);
    Stream stream_;
    std::string buffer_;
    std::string message_;
    Opcode message_op_ = kText;
    bool in_message_ = false;
    std::mt19937 random_;
};
}
