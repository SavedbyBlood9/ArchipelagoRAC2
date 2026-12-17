// SPDX-License-Identifier: MIT
// The bridge against a small local WebSocket server playing an Archipelago room: the handshake,
// Connect, items in, checks out, a ping answered, and a stop that does not hang.
#include <chrono>
#include <cstdlib>
#include <iostream>
#include <string>
#include <thread>
#include "bridge.hpp"
#include "native_data.hpp"
#include "net.hpp"
#include "websocket.hpp"
using namespace rac2ap;
using json = nlohmann::json;
using Clock = std::chrono::steady_clock;

namespace {
void require(bool ok, const char* what) {
    if (!ok) {
        std::cerr << "bridge assertion failed: " << what << "\n";
        std::exit(1);
    }
}

void send_all(net::socket_t s, const std::string& bytes) {
    std::size_t sent = 0;
    while (sent < bytes.size()) {
        const int n = net::send(s, bytes.data() + sent, bytes.size() - sent);
        require(n > 0, "the server could send");
        sent += static_cast<std::size_t>(n);
    }
}

// A server's frame: not masked.
std::string server_frame(ws::Opcode op, const std::string& payload) {
    const std::uint8_t mask[4] = {0, 0, 0, 0};
    std::string bytes = ws::frame(op, payload, mask);
    bytes[1] = char(bytes[1] & 0x7F);  // clear the mask bit
    const std::size_t header = payload.size() < 126 ? 2 : payload.size() <= 0xFFFF ? 4 : 10;
    bytes.erase(header, 4);  // and drop the (zero) mask
    return bytes;
}

// The next frame from the client (masked, as a client's must be).
void next_frame(net::socket_t s, std::string& buffer, ws::Opcode& op, std::string& payload) {
    bool fin;
    while (ws::unframe(buffer, op, fin, payload) == 0) {
        char bytes[4096];
        const int n = static_cast<int>(recv(s, bytes, sizeof bytes, 0));
        require(n > 0, "the client's frame came");
        buffer.append(bytes, static_cast<std::size_t>(n));
    }
}

json next_packet(net::socket_t s, std::string& buffer) {
    for (;;) {
        ws::Opcode op;
        std::string payload;
        next_frame(s, buffer, op, payload);
        if (op == ws::kText) {
            const json packets = json::parse(payload);
            require(packets.is_array() && packets.size() >= 1, "packets come as an array");
            return packets[0];
        }
    }
}

std::vector<long long> all_locations() {
    std::vector<long long> out;
    const json data = json::parse(kNativeData);  // kept: a loop over a temporary's member would dangle
    for (const json& row : data.at("locations")) out.push_back(row.at("id").get<long long>());
    return out;
}
}  // namespace

int main() {
    require(net::startup(), "networking");
    net::socket_t server = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    require(server != net::invalid, "a socket");
    sockaddr_in address{};
    address.sin_family = AF_INET;
    inet_pton(AF_INET, "127.0.0.1", &address.sin_addr);
    require(bind(server, reinterpret_cast<sockaddr*>(&address), sizeof address) == 0, "bind");
    net::socklen size = sizeof address;
    getsockname(server, reinterpret_cast<sockaddr*>(&address), &size);
    require(listen(server, 1) == 0, "listen");
    const int port = ntohs(address.sin_port);

    Bridge bridge;
    bridge.start("ws://127.0.0.1:" + std::to_string(port), "Tester", "");
    fd_set reads;
    FD_ZERO(&reads);
    FD_SET(server, &reads);
    timeval timeout{5, 0};
    require(select(net::nfds(server), &reads, nullptr, nullptr, &timeout) > 0, "the bridge connects");
    net::socket_t peer = accept(server, nullptr, nullptr);
    require(peer != net::invalid, "accept");
    net::set_recv_timeout_ms(peer, 5000);

    // The opening handshake.
    std::string request;
    char bytes[4096];
    while (request.find("\r\n\r\n") == std::string::npos) {
        const int n = static_cast<int>(recv(peer, bytes, sizeof bytes, 0));
        require(n > 0, "the handshake request");
        request.append(bytes, static_cast<std::size_t>(n));
    }
    require(request.rfind("GET / HTTP/1.1\r\n", 0) == 0, "a GET");
    const auto key_at = request.find("Sec-WebSocket-Key: ");
    require(key_at != std::string::npos, "a key");
    const std::string key = request.substr(key_at + 19, request.find("\r\n", key_at) - key_at - 19);
    send_all(peer, "HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n"
                   "Sec-WebSocket-Accept: " + ws::accept_key(key) + "\r\n\r\n");

    // RoomInfo, answered with Connect.
    std::string buffer;
    send_all(peer, server_frame(ws::kText, json::array({{{"cmd", "RoomInfo"}, {"seed_name", "seed-1"}}}).dump()));
    const json connect = next_packet(peer, buffer);
    require(connect["cmd"] == "Connect" && connect["name"] == "Tester" && connect["items_handling"] == 7, "Connect");

    // A ping, answered with a pong carrying the same bytes.
    send_all(peer, server_frame(ws::kPing, "hi"));
    ws::Opcode op;
    std::string payload;
    next_frame(peer, buffer, op, payload);
    require(op == ws::kPong && payload == "hi", "the pong");

    // Connected and the slot's items, split across two writes.
    json data{{"openrac", {{"format", 1}, {"game", "Ratchet & Clank 2"}, {"target", "rac2/ntsc"}, {"seed", "seed-1"},
                           {"player", 1}, {"starting_items", {115, 120}}, {"starting_weapon_ids", {115, 120}},
                           {"active_locations", all_locations()}}}};
    const std::string packets = server_frame(
        ws::kText, json::array({{{"cmd", "Connected"}, {"team", 0}, {"slot", 1}, {"checked_locations", json::array()},
                                 {"missing_locations", all_locations()}, {"slot_data", data}},
                                {{"cmd", "ReceivedItems"}, {"index", 0},
                                 {"items", {{{"item", 10}, {"location", 10}, {"player", 1}, {"flags", 1}}}}}})
                       .dump());
    send_all(peer, packets.substr(0, 7));
    std::this_thread::sleep_for(std::chrono::milliseconds(30));
    send_all(peer, packets.substr(7));
    json state = json::object();
    for (int i = 0; i < 300 && !state.value("synced", false); ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
        state = bridge.snapshot();
    }
    require(state.value("synced", false) && state["items"][0]["item"] == 10, "the items reach the game");

    // A check from the game reaches the server.
    require(bridge.send(json{{"type", "checks"}, {"identity", state["identity"]}, {"locations", {10}}}), "queued");
    json packet;
    do packet = next_packet(peer, buffer);
    while (packet["cmd"] != "LocationChecks");
    require(packet["locations"] == json({10}), "the check is sent");

    // A stop is quick, even with the server still connected.
    auto started = Clock::now();
    bridge.stop();
    require(Clock::now() - started < std::chrono::seconds(2), "stop is quick");
    net::close(peer);

    // And while connecting to an address that never answers.
    Bridge stuck;
    stuck.start("ws://10.255.255.1:38281", "Tester", "");
    std::this_thread::sleep_for(std::chrono::milliseconds(200));
    started = Clock::now();
    stuck.stop();
    require(Clock::now() - started < std::chrono::seconds(2), "stop interrupts a connect");

    // A wrong address is said plainly.
    Bridge wrong;
    wrong.start("http://example.com", "Tester", "");
    json said;
    for (int i = 0; i < 200 && said.is_null(); ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
        said = wrong.snapshot();
    }
    require(said.value("error", std::string()).find("ws://") != std::string::npos, "a bad address is explained");
    wrong.stop();

    net::close(server);
    net::cleanup();
    std::cout << "bridge handshake, items, checks, ping and stop passed\n";
    return 0;
}
