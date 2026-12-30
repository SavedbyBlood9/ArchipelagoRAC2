// SPDX-License-Identifier: MIT
// The Archipelago session (what the old Python sidecar's tests checked) and the WebSocket codec.
#include <cstdlib>
#include <iostream>
#include <stdexcept>
#include <string>
#include "native_data.hpp"
#include "session.hpp"
#include "websocket.hpp"

using rac2ap::Session;
using json = nlohmann::json;

namespace {
int failures = 0;
void check(bool ok, const char* what) {
    if (!ok) {
        std::cerr << "FAILED: " << what << "\n";
        ++failures;
    }
}

std::vector<long long> all_locations() {
    std::vector<long long> out;
    const json data = json::parse(kNativeData);  // kept: a loop over a temporary's member would dangle
    for (const json& row : data.at("locations")) out.push_back(row.at("id").get<long long>());
    return out;
}

// APRac2 0.6.5's fill_slot_data, with its defaults.
json slot_data(const json& changes = json::object()) {
    json data{{"death_link", 0}, {"starting_weapons", 0}, {"randomize_megacorp_vendor", 0},
              {"randomize_gadgetron_vendor", 0}, {"exclude_very_expensive_items", 1}, {"skip_wupash_nebula", 1},
              {"enable_bolt_multiplier", 0}, {"no_revisit_reward_change", 0}, {"no_kill_reward_degradation", 0},
              {"free_challenge_selection", 0}, {"nanotech_xp_multiplier", 100}, {"weapon_xp_multiplier", 100},
              {"extra_spaceship_challenge_locations", 0}, {"extra_arena_challenge_locations", 0},
              {"extra_hoverbike_race_locations", 0}, {"extend_weapon_progression", 0}, {"glitch_logic_difficulty", 0},
              {"victory_conditions", {"Defeat the Mutated Protopet"}},
              {"startable_coords", {"Oozla Coordinates", "Endako Coordinates", "Notak Coordinates"}},
              {"world_version", {0, 6, 5}}};
    data.update(changes);
    return data;
}

std::vector<json> connect(Session& session, const json& changes = json::object(), const json& extra = json::object()) {
    session.receive(json{{"cmd", "RoomInfo"}, {"seed_name", "seed-1"}});
    json packet{{"cmd", "Connected"}, {"team", 0}, {"slot", 1}, {"checked_locations", json::array()},
                {"missing_locations", all_locations()}, {"slot_data", slot_data(changes)}};
    packet.update(extra);
    return session.receive(packet);
}

bool has_cmd(const std::vector<json>& packets, const char* cmd) {
    for (const json& p : packets)
        if (p.value("cmd", "") == cmd) return true;
    return false;
}

void scouted_items_are_named() {
    Session session("Tester", "", "unit");
    const auto locations = all_locations();
    const auto out = connect(session, json::object(),
                             json{{"players", {{{"team", 0}, {"slot", 1}, {"alias", "Me"}, {"name", "Me"}},
                                               {{"team", 0}, {"slot", 2}, {"alias", "Friend"}, {"name", "Friend"}}}},
                                  {"slot_info", {{"1", {{"name", "Me"}, {"game", "Ratchet & Clank 2"}}},
                                                 {"2", {{"name", "Friend"}, {"game", "Other Game"}}}}}});
    json ask;
    for (const json& p : out)
        if (p["cmd"] == "GetDataPackage") ask = p;
    check(ask["games"] == json({"Other Game", "Ratchet & Clank 2"}), "the room's games are asked for");
    session.receive(json{{"cmd", "DataPackage"},
                         {"data", {{"games", {{"Other Game", {{"item_name_to_id", {{"Hookshot", 77}}}}},
                                              {"Ratchet & Clank 2", {{"item_name_to_id", {{"Heli-Pack", 1}}}}}}}}}});
    session.receive(json{{"cmd", "LocationInfo"},
                         {"locations", {{{"item", 77}, {"location", locations[0]}, {"player", 2}, {"flags", 1}},
                                        {{"item", 1}, {"location", locations[1]}, {"player", 1}, {"flags", 1}}}}});
    const json scouts = session.snapshot()["scouts"];
    check(scouts[std::to_string(locations[0])]["item_name"] == "Hookshot", "another game's item is named");
    check(scouts[std::to_string(locations[0])]["player_name"] == "Friend", "its player is named");
    check(scouts[std::to_string(locations[1])]["item_name"] == "Heli-Pack", "our own item is named");
}

void victory_conditions() {
    const json all{"Defeat the Mutated Protopet", "Get all Platinum Bolts", "Get all Weapons", "Get all Gadgets"};
    check(rac2ap::validate_slot_data(slot_data(json{{"victory_conditions", all}}))["victory_conditions"] == all,
          "every victory condition is kept");
    for (const json& none : {json(json::array()), json()}) {
        json data = slot_data();
        if (none.is_null()) data.erase("victory_conditions");
        else data["victory_conditions"] = none;
        check(rac2ap::validate_slot_data(data)["victory_conditions"] == json::array({"Defeat the Mutated Protopet"}),
              "none is the Protopet");
    }
    Session s("Tester", "", "unit");
    connect(s, json{{"victory_conditions", {"Get all Crystals"}}});
    check(s.refused() && s.error().find("Get all Crystals") != std::string::npos, "an unknown one is refused, by name");
}

// The slot's locations are the room's own list of them.
void active_locations() {
    Session some("Tester", "", "unit");
    connect(some, json::object(), json{{"checked_locations", {10}}, {"missing_locations", {11, 12}}});
    check(some.snapshot()["active_locations"] == json({10, 11, 12}), "the room's checked and missing locations");
    check(some.snapshot()["checked"] == json({10}), "the checked ones");
    Session newer("Tester", "", "unit");
    connect(newer, json{{"world_version", {0, 9, 1}}}, json{{"missing_locations", {10, 999}}});
    check(newer.refused() && newer.error().find("0.9.1") != std::string::npos, "a newer APWorld's locations are refused, by version");
}

void connect_identity_and_options() {
    Session session("Tester", "secret", "unit");
    const json c = session.receive(json{{"cmd", "RoomInfo"}, {"seed_name", "seed-1"}})[0];
    check(c["cmd"] == "Connect" && c["items_handling"] == 7, "Connect asks for every item");
    check(c["game"] == "Ratchet & Clank 2" && c["password"] == "secret" && c["name"] == "Tester", "Connect names the slot");
    Session again("Tester", "secret", "unit");
    const auto out = connect(again, json{{"nanotech_xp_multiplier", 600}, {"weapon_xp_multiplier", 30}});
    const json state = again.snapshot();
    check(state["connected"] == true && state["synced"] == false, "connected, not yet synced");
    check(state["options"]["nanotech_xp_multiplier"] == 600, "options are taken");
    check(has_cmd(out, "Sync") && has_cmd(out, "LocationScouts"), "Sync and scouts are asked for");
    check(state.dump().find("secret") == std::string::npos, "the password stays out of the state");
}

void received_history() {
    Session session("Tester", "", "unit");
    connect(session);
    const json item{{"item", 304}, {"location", 10}, {"player", 2}, {"flags", 0}};
    session.receive(json{{"cmd", "ReceivedItems"}, {"index", 0}, {"items", {item}}});
    session.receive(json{{"cmd", "ReceivedItems"}, {"index", 0}, {"items", {item}}});
    check(session.snapshot()["items"].size() == 1, "a replay adds nothing");
    const auto gap = session.receive(json{{"cmd", "ReceivedItems"}, {"index", 3}, {"items", {item}}});
    check(gap.size() == 1 && gap[0] == json{{"cmd", "Sync"}} && session.snapshot()["synced"] == false, "a gap asks for Sync");
    session.receive(json{{"cmd", "ReceivedItems"}, {"index", 0}, {"items", {item, item}}});
    check(session.snapshot()["synced"] == true && session.snapshot()["items"].size() == 2, "a full history syncs");
    session.receive(json{{"cmd", "ReceivedItems"}, {"index", 0}, {"items", {{{"item", 301}}}}});
    check(session.refused(), "a changed history is refused");
}

void checks_and_reconnect() {
    Session session("Tester", "", "unit");
    connect(session);
    session.receive(json{{"cmd", "ReceivedItems"}, {"index", 0}, {"items", json::array()}});
    const json identity = session.snapshot()["identity"];
    check(session.game_event(json{{"type", "checks"}, {"identity", {{"seed", "wrong"}, {"team", 0}, {"slot", 1}}},
                                  {"locations", {10}}})
              .empty(),
          "a foreign save's checks are ignored");
    const json event{{"type", "checks"}, {"identity", identity}, {"locations", {10}}};
    const auto sent = session.game_event(event);
    check(sent.size() == 1 && sent[0] == json{{"cmd", "LocationChecks"}, {"locations", {10}}}, "checks are sent");
    bool refused = false;
    try {
        json bad = event;
        bad["locations"] = {999999};
        session.game_event(bad);
    } catch (const std::invalid_argument&) {
        refused = true;
    }
    check(refused, "a location outside the seed is refused");
    session.disconnect();
    check(session.game_event(event).empty(), "nothing is sent while disconnected");
    const auto out = connect(session);
    bool resent = false;
    for (const json& p : out) resent = resent || p == json{{"cmd", "LocationChecks"}, {"locations", {10}}};
    check(resent, "checks are sent again on reconnecting");
}

void old_seed_and_bad_options() {
    Session session("Tester", "", "unit");
    connect(session, json{{"openrac", {{"format", 1}}}});
    check(session.refused() && session.error().find("0.7.4") != std::string::npos, "our own old APWorld's seed is refused");
    // As the PS2 client: a boolean for a toggle, and an option missing is its default.
    const json lean = rac2ap::validate_slot_data(json{{"death_link", true}});
    check(lean["death_link"] == 1 && lean["skip_wupash_nebula"] == 1 && lean["weapon_xp_multiplier"] == 100, "defaults");
    for (const auto& [key, value] : {std::pair<const char*, int>{"nanotech_xp_multiplier", 19},
                                     {"weapon_xp_multiplier", 601},
                                     {"extra_arena_challenge_locations", 2}}) {
        Session s("Tester", "", "unit");
        connect(s, json{{key, value}});
        check(s.refused() && s.error().find(key) != std::string::npos, "an option out of range is refused");
    }
}

void item_on_the_protopet() {
    const json data = json::parse(kNativeData);
    std::vector<int> pool{301, 401, 401, 303, 303, 303};
    for (const char* all : {"Get all Weapons", "Get all Gadgets"})
        for (const json& id : data["goals"][all]) pool.push_back(id);
    for (int id = 201; id <= 220; ++id) pool.push_back(id);
    for (int k = 0; k < 10; ++k) pool.push_back(302);
    for (int k = 1; k < 20; ++k) pool.push_back(301);
    const std::vector<int> start{201, 203, 206, 115, 120};
    const auto state = [&](int lost, const json& goals, bool solo) {
        json s{{"solo", solo}, {"options", {{"victory_conditions", goals}}}, {"active_locations", json::array()},
               {"scouts", json::object()}, {"items", json::array()}};
        auto left = pool;
        for (int id : start) {
            left.erase(std::find(left.begin(), left.end(), id));
            s["items"].push_back({{"item", id}, {"location", -2}});
        }
        if (lost != 304) left.erase(std::find(left.begin(), left.end(), lost));
        left.push_back(304);
        for (std::size_t k = 0; k < left.size(); ++k) {
            s["active_locations"].push_back(10 + k);
            s["scouts"][std::to_string(10 + k)] = {{"item", left[k]}, {"location", 10 + k}, {"player", 1}};
        }
        s["items"].push_back({{"item", left[0]}, {"location", 10}});  // a location's, checked: counted once
        return s;
    };
    const json weapons{"Get all Weapons"}, protopet{"Defeat the Mutated Protopet", "Get all Weapons"};
    for (int lost : {107, 13, 215, 303, 302, 301, 401})
        check(rac2ap::protopet_item(state(lost, weapons, true)) == lost, "the item nowhere else is the Protopet's");
    check(rac2ap::protopet_item(state(304, weapons, true)) == 0, "a filler item is not missed");
    check(rac2ap::protopet_item(state(107, protopet, true)) == 0, "the Protopet is a goal: it holds nothing");
    check(rac2ap::protopet_item(state(107, weapons, false)) == 0, "with other players it is not told");
    json early = state(107, weapons, true);
    early["scouts"].erase("12");
    check(rac2ap::protopet_item(early) == -1, "not before every location is scouted");
    json two = state(107, weapons, true);
    two["scouts"]["12"]["item"] = 304;
    check(rac2ap::protopet_item(two) == 0, "two missing: no guess");
    json given = state(107, weapons, true);
    given["items"].push_back({{"item", 107}, {"location", -1}});
    check(rac2ap::protopet_item(given) == 0, "the host gave it already");
    Session s("Tester", "", "unit");
    connect(s, json::object(), json{{"slot_info", {{"1", {{"name", "Tester"}, {"game", "Ratchet & Clank 2"}}}}}});
    check(s.snapshot()["solo"] == true, "one slot in the room");
    connect(s, json::object(), json{{"slot_info", {{"1", {{"name", "Tester"}, {"game", "Ratchet & Clank 2"}}},
                                                   {"2", {{"name", "Friend"}, {"game", "Other Game"}}}}}});
    check(s.snapshot()["solo"] == false, "two");
}

void refusals() {
    for (const auto& [reason, words] : {std::pair<const char*, const char*>{"InvalidSlot", "no slot named \"Tester\""},
                                        {"InvalidPassword", "Password setting"},
                                        {"InvalidGame", "plays another game"},
                                        {"IncompatibleVersion", "newer ArchipelagoRAC2"},
                                        {"SomethingNew", "SomethingNew"}}) {
        Session s("Tester", "secret", "unit");
        s.receive(json{{"cmd", "ConnectionRefused"}, {"errors", {reason}}});
        check(s.refused() && s.error().find(words) != std::string::npos && s.error().find(reason) != std::string::npos,
              "a refusal says why");
        check(s.error().size() <= 110 && s.error().find("secret") == std::string::npos, "in a short line, without the password");
    }
    Session s("Tester", "", "unit");
    s.receive(json{{"cmd", "ConnectionRefused"}});
    check(s.refused() && s.error().find("no reason") != std::string::npos, "none given");
}

void goal_and_deathlink() {
    Session session("Tester", "", "unit");
    check(has_cmd(connect(session, json{{"death_link", 1}}), "ConnectUpdate"), "DeathLink is joined");
    session.receive(json{{"cmd", "ReceivedItems"}, {"index", 0}, {"items", json::array()}});
    const json identity = session.snapshot()["identity"];
    const auto goal = session.game_event(json{{"type", "goal"}, {"identity", identity}});
    check(goal.size() == 1 && goal[0] == json{{"cmd", "StatusUpdate"}, {"status", 30}}, "the goal is sent");
    const json death{{"type", "death"}, {"identity", identity}, {"event_id", "death-1"}};
    const auto bounce = session.game_event(death);
    check(bounce.size() == 1 && bounce[0]["cmd"] == "Bounce", "a death is bounced");
    check(session.game_event(death).empty(), "the same death is bounced once");
    session.receive(json{{"cmd", "Bounced"}, {"tags", {"DeathLink"}}, {"data", bounce[0]["data"]}});
    check(session.snapshot()["death_events"].empty(), "our own death does not come back");
    session.receive(json{{"cmd", "Bounced"}, {"tags", {"DeathLink"}}, {"data", {{"time", 1}, {"source", "Other"}}}});
    check(session.snapshot()["death_events"].size() == 1, "another player's death comes in");
}

void websocket_codec() {
    using namespace rac2ap::ws;
    // RFC 6455's own example key.
    check(accept_key("dGhlIHNhbXBsZSBub25jZQ==") == "s3pPLMBiTxaQ9kYGzzhZRbK+xOo=", "Sec-WebSocket-Accept");
    const std::uint8_t mask[4] = {1, 2, 3, 4};
    for (std::size_t size : {std::size_t(5), std::size_t(300), std::size_t(70000)}) {
        const std::string payload(size, 'x');
        std::string bytes = frame(kText, payload, mask);
        Opcode op;
        bool fin;
        std::string out;
        std::string partial = bytes.substr(0, bytes.size() - 1);
        check(unframe(partial, op, fin, out) == 0, "half a frame waits");
        check(unframe(bytes, op, fin, out) == 1 && op == kText && fin && out == payload && bytes.empty(),
              "a frame round-trips (masked payload undone)");
    }
    std::string huge = std::string("\x81\x7f", 2) + std::string("\x00\x00\x00\x00\x10\x00\x00\x00", 8);
    Opcode op;
    bool fin;
    std::string out;
    check(unframe(huge, op, fin, out) == -1, "a frame past the limit is refused");

    Target t;
    std::string error;
    check(parse_target("archipelago.gg:38281", t, error) && t.host == "archipelago.gg" && t.port == 38281 && t.try_tls
              && t.try_plain,
          "host:port tries both");
    check(parse_target(" wss://archipelago.gg:12345/ ", t, error) && t.port == 12345 && t.try_tls && !t.try_plain,
          "wss:// is TLS only");
    check(parse_target("ws://localhost:38281", t, error) && t.host == "localhost" && !t.try_tls && t.try_plain,
          "ws:// is plain only");
    check(parse_target("[::1]:5000", t, error) && t.host == "::1" && t.port == 5000, "IPv6 in brackets");
    check(parse_target("archipelago.gg", t, error) && t.port == 38281, "the default port");
    check(!parse_target("http://archipelago.gg", t, error), "another scheme is refused");
    check(!parse_target("archipelago.gg:99999", t, error), "a bad port is refused");
    check(!parse_target("", t, error), "an empty address is refused");
}
}  // namespace

int main() {
    scouted_items_are_named();
    victory_conditions();
    active_locations();
    connect_identity_and_options();
    received_history();
    checks_and_reconnect();
    old_seed_and_bad_options();
    refusals();
    item_on_the_protopet();
    goal_and_deathlink();
    websocket_codec();
    if (failures) return 1;
    std::cout << "session and WebSocket codec checks passed\n";
    return 0;
}
