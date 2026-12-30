// SPDX-License-Identifier: MIT
// The mod's client in a real Archipelago room, without the game (tools/test_room.py runs it): joins as
// the slot, checks every location the room has for it, reports the goal, and prints the state as JSON
// before and after.
#include <chrono>
#include <iostream>
#include <thread>
#include "bridge.hpp"
#include "session.hpp"

using json = nlohmann::json;

int main(int argc, char** argv) {
    if (argc != 3) {
        std::cerr << "usage: room_client <server> <slot>\n";
        return 2;
    }
    rac2ap::Bridge bridge;
    bridge.start(argv[1], argv[2], "");
    const auto until = [&](auto done) {
        json state;
        for (int i = 0; i < 1500; ++i) {
            state = bridge.snapshot();
            if (state.is_object() && done(state)) return state;
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
        }
        std::cerr << "timed out: " << (state.is_object() ? state.value("error", std::string()) : "no state") << "\n";
        std::exit(1);
    };
    const json joined = until([](const json& s) {
        return s["synced"] == true && s["scouts"].size() == s["active_locations"].size();
    });
    bridge.send(json{{"type", "checks"}, {"identity", joined["identity"]}, {"locations", joined["active_locations"]}});
    const json played = until([](const json& s) { return s["checked"] == s["active_locations"]; });
    bridge.send(json{{"type", "goal"}, {"identity", joined["identity"]}});
    std::this_thread::sleep_for(std::chrono::milliseconds(500));
    bridge.stop();
    std::cout << json{{"joined", joined}, {"played", played}, {"protopet_item", rac2ap::protopet_item(joined)}}.dump() << "\n";
    return 0;
}
