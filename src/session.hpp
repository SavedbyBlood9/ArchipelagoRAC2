// SPDX-License-Identifier: MIT
// The Archipelago protocol state for this slot, apart from sockets and game memory: what the
// server's packets mean, the packets to answer with, and the state the game reads (snapshot()).
// The seeds are APRac2's (github.com/jacobmix/APRac2, rac2.apworld), as its own client reads them.
#pragma once
#include <map>
#include <set>
#include <string>
#include <vector>
#include "json.hpp"

namespace rac2ap {
class Session {
public:
    using json = nlohmann::json;
    Session(std::string slot, std::string password, std::string uuid);

    // A packet from the server: the packets to send back.
    std::vector<json> receive(const json& packet);
    // An event from the game (checks, goal, death): the packets to send. Throws
    // std::invalid_argument for a malformed one.
    std::vector<json> game_event(const json& event);
    void disconnect();

    // What the game reads: {"type":"state","connected",...} (the same as the old sidecar sent).
    json snapshot() const;

    bool connected() const { return connected_; }
    bool refused() const { return refused_; }
    const std::string& error() const { return error_; }
    void set_error(std::string error) { error_ = std::move(error); }
    // Bumped by every change the game could see.
    unsigned version() const { return version_; }

private:
    std::vector<json> reject(std::string reason);
    json named_scouts() const;
    json named_items() const;

    std::set<long long> item_ids_, location_ids_;
    std::string slot_, password_, uuid_;
    std::string seed_;
    bool have_seed_ = false;
    json identity_;
    json options_;
    std::set<long long> active_;
    bool connected_ = false, synced_ = false, refused_ = false;
    std::vector<json> items_;
    std::set<long long> checked_;
    std::map<std::string, json> scouted_;
    std::map<long long, std::string> player_names_;
    std::map<long long, std::string> slot_games_;
    bool solo_ = false;  // the room's only slot
    std::map<std::string, std::map<long long, std::string>> item_names_;
    std::set<long long> pending_;
    bool goal_ = false;
    std::string error_;
    std::vector<json> deaths_;
    double last_death_ = 0;
    std::string last_native_death_;
    unsigned version_ = 0;
};

// The seed's slot data checked and its options given their defaults: what Connected's options
// become. Throws std::invalid_argument saying what is wrong.
nlohmann::json validate_slot_data(const nlohmann::json& data);

// What the Mutated Protopet holds, from a snapshot: an item's id, 0 for nothing known, -1 until the
// locations are scouted. Without the Protopet among the victory conditions, APRac2 (0.6.5) lets an item
// of the pool be placed on it, but the server has no such location and never sends it. The pool is the
// same in every seed, so in a room of one player the item is the one that is nowhere else. With other
// players it can be in their games, or theirs on our Protopet: not told.
int protopet_item(const nlohmann::json& state);
}
