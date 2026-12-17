// SPDX-License-Identifier: MIT
// The WebSocket client (websocket.hpp).
#include "websocket.hpp"

#include <algorithm>
#include <cctype>
#include <chrono>

#include <mbedtls/base64.h>
#include <mbedtls/sha1.h>

namespace rac2ap::ws {
namespace {
using Clock = std::chrono::steady_clock;

std::string base64(const unsigned char* data, std::size_t size) {
    std::string out(4 * ((size + 2) / 3) + 1, '\0');
    std::size_t written = 0;
    mbedtls_base64_encode(reinterpret_cast<unsigned char*>(&out[0]), out.size(), &written, data, size);
    out.resize(written);
    return out;
}

std::string lower(std::string text) {
    std::transform(text.begin(), text.end(), text.begin(), [](unsigned char c) { return char(std::tolower(c)); });
    return text;
}

std::string trim(const std::string& text) {
    const auto first = text.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) return {};
    return text.substr(first, text.find_last_not_of(" \t\r\n") - first + 1);
}

int remaining_ms(Clock::time_point deadline) {
    const auto left = std::chrono::duration_cast<std::chrono::milliseconds>(deadline - Clock::now()).count();
    return left > 0 ? static_cast<int>(left) : 0;
}
}  // namespace

std::string frame(Opcode op, const std::string& payload, const std::uint8_t mask[4]) {
    std::string out;
    out.reserve(payload.size() + 14);
    out.push_back(char(0x80 | op));
    const std::uint64_t size = payload.size();
    if (size < 126) out.push_back(char(0x80 | size));
    else if (size <= 0xFFFF) {
        out.push_back(char(0x80 | 126));
        out.push_back(char(size >> 8));
        out.push_back(char(size));
    } else {
        out.push_back(char(0x80 | 127));
        for (int shift = 56; shift >= 0; shift -= 8) out.push_back(char(size >> shift));
    }
    out.append(reinterpret_cast<const char*>(mask), 4);
    for (std::size_t i = 0; i < payload.size(); ++i) out.push_back(char(payload[i] ^ mask[i % 4]));
    return out;
}

int unframe(std::string& buffer, Opcode& op, bool& fin, std::string& payload) {
    if (buffer.size() < 2) return 0;
    const auto* b = reinterpret_cast<const unsigned char*>(buffer.data());
    fin = (b[0] & 0x80) != 0;
    op = Opcode(b[0] & 0x0F);
    const bool masked = (b[1] & 0x80) != 0;
    std::uint64_t size = b[1] & 0x7F;
    std::size_t header = 2;
    if (size == 126) {
        if (buffer.size() < 4) return 0;
        size = (std::uint64_t(b[2]) << 8) | b[3];
        header = 4;
    } else if (size == 127) {
        if (buffer.size() < 10) return 0;
        size = 0;
        for (int i = 0; i < 8; ++i) size = (size << 8) | b[2 + i];
        header = 10;
    }
    if (size > kMaxMessage) return -1;
    const std::size_t mask_at = header;
    if (masked) header += 4;
    if (buffer.size() < header + size) return 0;
    payload.assign(buffer, header, static_cast<std::size_t>(size));
    if (masked)
        for (std::size_t i = 0; i < payload.size(); ++i) payload[i] = char(payload[i] ^ buffer[mask_at + i % 4]);
    buffer.erase(0, header + static_cast<std::size_t>(size));
    return 1;
}

std::string accept_key(const std::string& key) {
    const std::string text = key + "258EAFA5-E914-47DA-95CA-C5AB0DC85B11";
    unsigned char digest[20];
    mbedtls_sha1(reinterpret_cast<const unsigned char*>(text.data()), text.size(), digest);
    return base64(digest, sizeof digest);
}

bool parse_target(const std::string& input, Target& target, std::string& error) {
    std::string text = trim(input);
    target = Target{};
    const std::string scheme = lower(text.substr(0, std::min<std::size_t>(text.size(), 6)));
    if (scheme.rfind("wss://", 0) == 0) {
        target.try_plain = false;
        text.erase(0, 6);
    } else if (scheme.rfind("ws://", 0) == 0) {
        target.try_tls = false;
        text.erase(0, 5);
    } else if (text.find("://") != std::string::npos) {
        error = "Use the room's address as host:port, or with ws:// or wss://";
        return false;
    }
    text = text.substr(0, text.find('/'));
    std::string port;
    if (!text.empty() && text[0] == '[') {
        const auto close = text.find(']');
        if (close == std::string::npos) {
            error = "Unclosed [ in the server address";
            return false;
        }
        target.host = text.substr(1, close - 1);
        if (close + 1 < text.size()) {
            if (text[close + 1] != ':') {
                error = "Expected :port after the server's address";
                return false;
            }
            port = text.substr(close + 2);
        }
    } else {
        const auto colon = text.rfind(':');
        target.host = text.substr(0, colon);
        if (colon != std::string::npos) port = text.substr(colon + 1);
    }
    if (target.host.empty()) {
        error = "Set the Server setting to the room's address, like archipelago.gg:38281";
        return false;
    }
    if (!port.empty()) {
        if (port.size() > 5 || !std::all_of(port.begin(), port.end(), [](unsigned char c) { return std::isdigit(c); })
            || std::stoi(port) < 1 || std::stoi(port) > 65535) {
            error = "The server's port must be a number from 1 to 65535";
            return false;
        }
        target.port = std::stoi(port);
    }
    return true;
}

Client::Client(const std::atomic<bool>* running) : random_(std::random_device{}()) { stream_.cancel_on(running); }

bool Client::open(const std::string& host, int port, bool tls, int timeout_ms, std::string& error) {
    close();
    const auto deadline = Clock::now() + std::chrono::milliseconds(timeout_ms);
    if (!stream_.open(host, port, tls, timeout_ms, error)) return false;
    unsigned char nonce[16];
    for (auto& byte : nonce) byte = static_cast<unsigned char>(random_());
    const std::string key = base64(nonce, sizeof nonce);
    const std::string name = host.find(':') != std::string::npos ? "[" + host + "]" : host;
    const std::string request = "GET / HTTP/1.1\r\nHost: " + name + ":" + std::to_string(port)
        + "\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Key: " + key
        + "\r\nSec-WebSocket-Version: 13\r\nUser-Agent: ArchipelagoRAC2\r\n\r\n";
    if (!stream_.write(request.data(), request.size(), remaining_ms(deadline))) {
        error = "The server closed the connection";
        close();
        return false;
    }
    std::string response;
    std::size_t end;
    while ((end = response.find("\r\n\r\n")) == std::string::npos) {
        char bytes[4096];
        const long n = stream_.read(bytes, sizeof bytes, remaining_ms(deadline));
        if (n <= 0 || response.size() > 16384) {
            error = n == 0 ? "The server did not answer in time" : "The server closed the connection";
            close();
            return false;
        }
        response.append(bytes, static_cast<std::size_t>(n));
    }
    buffer_ = response.substr(end + 4);
    const std::string head = lower(response.substr(0, end));
    const auto line_end = head.find("\r\n");
    if (head.substr(0, line_end).find(" 101") == std::string::npos) {
        error = "Not a WebSocket server: " + trim(response.substr(0, line_end));
        close();
        return false;
    }
    bool accepted = false;
    for (std::size_t at = line_end; at != std::string::npos && !accepted;) {
        const auto next = head.find("\r\n", at + 2);
        const std::string line = head.substr(at + 2, next == std::string::npos ? std::string::npos : next - at - 2);
        const auto colon = line.find(':');
        if (colon != std::string::npos && trim(line.substr(0, colon)) == "sec-websocket-accept") {
            // The header's value as sent (base64 is case-sensitive).
            const std::string original = response.substr(at + 2 + colon + 1, line.size() - colon - 1);
            accepted = trim(original) == accept_key(key);
        }
        at = next;
    }
    if (!accepted) {
        error = "The server's WebSocket handshake did not check out";
        close();
        return false;
    }
    return true;
}

void Client::close() {
    stream_.close();
    buffer_.clear();
    message_.clear();
    in_message_ = false;
}

bool Client::send_frame(Opcode op, const std::string& payload) {
    std::uint8_t mask[4];
    for (auto& byte : mask) byte = static_cast<std::uint8_t>(random_());
    const std::string bytes = frame(op, payload, mask);
    return stream_.write(bytes.data(), bytes.size());
}

bool Client::send_text(const std::string& text) {
    if (!stream_.is_open()) return false;
    if (send_frame(kText, text)) return true;
    close();
    return false;
}

int Client::receive(std::string& text, int timeout_ms) {
    if (!stream_.is_open()) return -1;
    const auto deadline = Clock::now() + std::chrono::milliseconds(timeout_ms);
    for (;;) {
        Opcode op;
        bool fin;
        std::string payload;
        const int got = unframe(buffer_, op, fin, payload);
        if (got < 0) {
            close();
            return -1;
        }
        if (got == 0) {
            char bytes[16384];
            const long n = stream_.read(bytes, sizeof bytes, remaining_ms(deadline));
            if (n == 0) return 0;
            if (n < 0) {
                close();
                return -1;
            }
            buffer_.append(bytes, static_cast<std::size_t>(n));
            continue;
        }
        switch (op) {
        case kPing:
            if (!send_frame(kPong, payload)) {
                close();
                return -1;
            }
            break;
        case kPong:
            break;
        case kClose:
            send_frame(kClose, payload.substr(0, 2));
            close();
            return -1;
        case kText:
        case kBinary:
        case kContinuation:
            if ((op == kContinuation) != in_message_) {  // a new message inside one, or a stray piece
                close();
                return -1;
            }
            if (op != kContinuation) {
                message_op_ = op;
                message_.clear();
            }
            if (message_.size() + payload.size() > kMaxMessage) {
                close();
                return -1;
            }
            message_ += payload;
            in_message_ = !fin;
            if (fin && message_op_ == kText) {
                text = std::move(message_);
                message_.clear();
                return 1;
            }
            break;
        default:
            close();
            return -1;
        }
    }
}
}  // namespace rac2ap::ws
