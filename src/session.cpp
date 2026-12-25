// SPDX-License-Identifier: MIT
// The Archipelago protocol state (session.hpp).
#include "session.hpp"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <stdexcept>
#include "native_data.hpp"

namespace rac2ap {
using json = nlohmann::json;
namespace {
const char* const kGame = "Ratchet & Clank 2";
const char* const kDiscs[] = {"ntsc", "pal", "ntsc2"};

// The seed's options, their defaults and ranges: apworld/rac2_openrac/native.py's OPTION_KEYS,
// DEFAULTS and RANGES (tests/test_template.py keeps the two the same).
struct Option {
    const char* key;
    long long fallback, lo, hi;
};
const Option kOptions[] = {
    {"death_link", 0, 0, 1},
    {"starting_weapons", 0, 0, 3},
    {"randomize_megacorp_vendor", 0, 0, 1},
    {"randomize_gadgetron_vendor", 0, 0, 1},
    {"randomize_armor_vendor", 0, 0, 1},
    {"progressive_armor", 0, 0, 1},
    {"exclude_very_expensive_items", 1, 0, 1},
    {"skip_wupash_nebula", 1, 0, 1},
    {"enable_bolt_multiplier", 0, 0, 1},
    {"no_revisit_reward_change", 0, 0, 1},
    {"no_kill_reward_degradation", 0, 0, 1},
    {"no_arena_reward_degradation", 0, 0, 1},
    {"challenge_mode_bolt_rewards", 0, 0, 1},
    {"pack_size_platinum_bolts", 1, 1, 40},
    {"free_challenge_selection", 0, 0, 1},
    {"nanotech_xp_multiplier", 100, 20, 600},
    {"weapon_xp_multiplier", 100, 30, 600},
    {"extra_spaceship_challenge_locations", 0, 0, 1},
    {"extra_hoverbike_race_locations", 0, 0, 1},
    {"extra_arena_challenge_locations", 0, 0, 1},
    {"extend_weapon_progression", 0, 0, 1},
    {"first_person_mode_glitch_in_logic", 0, 0, 3},
};

[[noreturn]] void fail(const std::string& why) { throw std::invalid_argument(why); }

bool is_int(const json& value) { return value.is_number_integer(); }  // not a bool, not a float

// A list of whole numbers (missing: empty), or a failure saying which.
std::set<long long> int_set(const json& packet, const char* key) {
    std::set<long long> out;
    if (!packet.contains(key) || packet[key].is_null()) return out;
    const json& list = packet[key];
    if (!list.is_array()) fail(std::string("Malformed ") + key);
    for (const json& value : list) {
        if (!is_int(value)) fail(std::string("Malformed ") + key);
        out.insert(value.get<long long>());
    }
    return out;
}

json sorted(const std::set<long long>& values) { return json(std::vector<long long>(values.begin(), values.end())); }

std::string text_of(const json& value) {
    if (value.is_string()) return value.get<std::string>();
    if (value.is_null()) return {};
    return value.dump();
}

double now_seconds() {
    return std::chrono::duration<double>(std::chrono::system_clock::now().time_since_epoch()).count();
}
}  // namespace

json validate_slot_data(const json& data) {
    if (!data.is_object() || !data.contains("openrac") || !data["openrac"].is_object())
        fail("This seed is from the PS2 APWorld; regenerate with rac2_openrac.apworld");
    const json& native = data["openrac"];
    const json target = native.value("target", json());
    const bool known_target = target.is_string()
        && (target == "rac2" || target == "rac2/ntsc" || target == "rac2/pal" || target == "rac2/ntsc2");
    if (native.value("format", json()) != json(1) || native.value("game", json()) != json(kGame) || !known_target)
        fail("Unsupported APRac2 OpenRAC seed format or game target");
    if (native.contains("supported_discs") && !native["supported_discs"].is_null()) {
        const json& discs = native["supported_discs"];
        std::set<std::string> seen;
        bool good = discs.is_array() && !discs.empty();
        for (const json& disc : good ? discs : json::array()) {
            const bool known = disc.is_string()
                && std::any_of(std::begin(kDiscs), std::end(kDiscs), [&](const char* d) { return disc == d; });
            good = good && known && seen.insert(disc.get<std::string>()).second;
        }
        if (!good) fail("Unsupported disc list in native slot data");
    }
    if (!native.contains("seed") || !native["seed"].is_string() || native["seed"].get<std::string>().empty())
        fail("Missing seed identity");
    if (!native.contains("player") || !is_int(native["player"]) || native["player"].get<long long>() <= 0)
        fail("Invalid player identity");
    for (const char* key : {"starting_items", "starting_weapon_ids", "active_locations"}) {
        const json list = native.value(key, json());
        bool good = list.is_array();
        for (const json& value : good ? list : json::array()) good = good && is_int(value) && value.get<long long>() > 0;
        if (!good) fail(std::string("Invalid ") + key);
    }
    const auto& active = native["active_locations"];
    if (std::set<long long>(active.begin(), active.end()).size() != active.size()) fail("Duplicate active locations");
    if (native["starting_weapon_ids"].size() != 2) fail("Expected two starting weapons");
    json out = json::object();
    for (const Option& option : kOptions) {
        json value = data.contains(option.key) ? data[option.key] : json(option.fallback);
        if (value.is_boolean()) value = value.get<bool>() ? 1 : 0;
        if (!is_int(value) || value.get<long long>() < option.lo || value.get<long long>() > option.hi)
            fail(std::string(option.key) + " must be an integer from " + std::to_string(option.lo) + " to "
                 + std::to_string(option.hi));
        out[option.key] = value;
    }
    out["openrac"] = native;
    return out;
}

Session::Session(std::string slot, std::string password, std::string uuid)
    : slot_(std::move(slot)), password_(std::move(password)), uuid_(std::move(uuid)) {
    const json data = json::parse(kNativeData);
    for (const json& row : data.at("items")) item_ids_.insert(row.at("id").get<long long>());
    for (const json& row : data.at("locations")) location_ids_.insert(row.at("id").get<long long>());
}

void Session::disconnect() {
    connected_ = synced_ = false;
    ++version_;
}

std::vector<json> Session::reject(std::string reason) {
    error_ = std::move(reason);
    refused_ = true;
    connected_ = synced_ = false;
    ++version_;
    return {};
}

json Session::named_scouts() const {
    json out = json::object();
    for (const auto& [key, scout] : scouted_) {
        json row = scout;
        const json player = row.value("player", json());
        if (is_int(player)) {
            const long long slot = player.get<long long>();
            const auto game = slot_games_.find(slot);
            const json item = row.value("item", json());
            if (game != slot_games_.end() && is_int(item)) {
                const auto names = item_names_.find(game->second);
                if (names != item_names_.end()) {
                    const auto name = names->second.find(item.get<long long>());
                    if (name != names->second.end()) row["item_name"] = name->second;
                }
            }
            const auto player_name = player_names_.find(slot);
            if (player_name != player_names_.end()) row["player_name"] = player_name->second;
        }
        out[key] = row;
    }
    return out;
}

json Session::snapshot() const {
    const std::size_t first_death = deaths_.size() > 32 ? deaths_.size() - 32 : 0;
    return json{{"type", "state"},
                {"connected", connected_},
                {"synced", synced_},
                {"identity", identity_},
                {"options", options_},
                {"items", items_},
                {"checked", sorted(checked_)},
                {"scouts", named_scouts()},
                {"goal", goal_},
                {"error", error_},
                {"death_events", std::vector<json>(deaths_.begin() + first_death, deaths_.end())}};
}

std::vector<json> Session::receive(const json& packet) {
    ++version_;
    if (!packet.is_object()) return reject("Malformed Archipelago packet");
    const json cmd = packet.value("cmd", json());
    if (cmd == "RoomInfo") {
        const json seed = packet.value("seed_name", json());
        if (!seed.is_string() || seed.get<std::string>().empty()) return reject("Server did not provide a seed name");
        if (have_seed_ && seed != seed_)
            return reject("Server changed seeds; restart the game and start a matching campaign");
        seed_ = seed.get<std::string>();
        have_seed_ = true;
        return {json{{"cmd", "Connect"},
                     {"game", kGame},
                     {"name", slot_},
                     {"password", password_.empty() ? json() : json(password_)},
                     {"uuid", uuid_},
                     {"version", {{"major", 0}, {"minor", 6}, {"build", 9}, {"class", "Version"}}},
                     {"items_handling", 7},
                     {"tags", {"AP"}},
                     {"slot_data", true}}};
    }
    if (cmd == "ConnectionRefused") {
        std::string errors;
        for (const json& e : packet.value("errors", json::array())) errors += (errors.empty() ? "" : ", ") + text_of(e);
        return reject("Connection refused: " + errors);
    }
    if (cmd == "Connected") {
        json options, identity;
        std::set<long long> active, checked;
        long long team = 0, slot = 0;
        try {
            options = validate_slot_data(packet.value("slot_data", json()));
            const json t = packet.value("team", json()), s = packet.value("slot", json());
            if (!is_int(t) || t.get<long long>() < 0 || !is_int(s) || s.get<long long>() <= 0)
                fail("Invalid server slot identity");
            team = t.get<long long>();
            slot = s.get<long long>();
            const json& native = options["openrac"];
            if (native["seed"] != seed_ || native["player"] != slot)
                fail("Native seed metadata does not match this server slot");
            active = std::set<long long>(native["active_locations"].begin(), native["active_locations"].end());
            checked = int_set(packet, "checked_locations");
            std::set<long long> known = checked;
            const auto missing = int_set(packet, "missing_locations");
            known.insert(missing.begin(), missing.end());
            if (active != known || !std::includes(location_ids_.begin(), location_ids_.end(), active.begin(), active.end()))
                fail("Server locations differ from the native seed metadata");
            for (const json& item : native["starting_items"])
                if (!item_ids_.count(item.get<long long>())) fail("Unknown starting item");
            identity = json{{"seed", seed_}, {"team", team}, {"slot", slot}};
            if (!identity_.is_null() && identity != identity_) fail("Slot identity changed; restart the game");
        } catch (const std::exception& error) {
            return reject(error.what());
        }
        identity_ = identity;
        options_ = options;
        active_ = active;
        player_names_.clear();
        for (const json& p : packet.value("players", json::array())) {
            if (!p.is_object() || !is_int(p.value("slot", json())) || p.value("team", json()) != json(team)) continue;
            std::string name = text_of(p.value("alias", json()));
            if (name.empty()) name = text_of(p.value("name", json()));
            player_names_[p["slot"].get<long long>()] = name;
        }
        slot_games_.clear();
        const json info = packet.value("slot_info", json::object());
        if (info.is_object())
            for (const auto& [key, value] : info.items())
                if (value.is_object() && !key.empty() && std::all_of(key.begin(), key.end(), [](unsigned char c) { return std::isdigit(c) != 0; }))
                    slot_games_[std::stoll(key)] = text_of(value.value("game", json("")));
        slot_games_.emplace(slot, kGame);
        connected_ = true;
        synced_ = refused_ = false;
        error_.clear();
        items_.clear();
        checked_ = checked;
        std::set<std::string> games;
        for (const auto& entry : slot_games_) games.insert(entry.second);
        std::vector<json> out{json{{"cmd", "Sync"}},
                              json{{"cmd", "LocationScouts"}, {"locations", sorted(active)}, {"create_as_hint", 0}},
                              json{{"cmd", "GetDataPackage"}, {"games", std::vector<std::string>(games.begin(), games.end())}}};
        if (options_["death_link"] != 0) out.push_back(json{{"cmd", "ConnectUpdate"}, {"tags", {"AP", "DeathLink"}}});
        if (!pending_.empty()) out.push_back(json{{"cmd", "LocationChecks"}, {"locations", sorted(pending_)}});
        if (goal_) out.push_back(json{{"cmd", "StatusUpdate"}, {"status", 30}});
        return out;
    }
    if (!connected_) return {};
    if (cmd == "ReceivedItems") {
        const json index_value = packet.value("index", json()), rows = packet.value("items", json());
        if (!is_int(index_value) || index_value.get<long long>() < 0 || !rows.is_array())
            return reject("Malformed ReceivedItems");
        for (const json& row : rows)
            if (!row.is_object() || !is_int(row.value("item", json())) || !item_ids_.count(row["item"].get<long long>()))
                return reject("Received an unknown APRac2 item; update the matching APWorld and mod");
        const auto index = static_cast<std::size_t>(index_value.get<long long>());
        if (index > items_.size() || (!synced_ && index != 0)) {
            synced_ = false;
            return {json{{"cmd", "Sync"}}};
        }
        std::vector<json> incoming;
        for (const json& row : rows)
            incoming.push_back(json{{"item", row["item"]},
                                    {"location", row.value("location", json(0))},
                                    {"player", row.value("player", json(0))},
                                    {"flags", row.value("flags", json(0))}});
        const std::size_t overlap = std::min(incoming.size(), items_.size() - index);
        if (!std::equal(incoming.begin(), incoming.begin() + overlap, items_.begin() + index))
            return reject("ReceivedItems history changed for this slot");
        if (index == 0 && incoming.size() < items_.size()) {
            synced_ = false;
            return {json{{"cmd", "Sync"}}};
        }
        for (std::size_t i = 0; i < incoming.size(); ++i) {
            if (index + i < items_.size()) items_[index + i] = incoming[i];
            else items_.push_back(incoming[i]);
        }
        synced_ = true;
    } else if (cmd == "RoomUpdate") {
        try {
            const auto more = int_set(packet, "checked_locations");
            checked_.insert(more.begin(), more.end());
        } catch (const std::exception&) {
        }
    } else if (cmd == "LocationInfo") {
        for (const json& row : packet.value("locations", json::array()))
            if (row.is_object() && is_int(row.value("location", json())) && active_.count(row["location"].get<long long>()))
                scouted_[std::to_string(row["location"].get<long long>())] = row;
    } else if (cmd == "DataPackage") {
        const json data = packet.value("data", json::object());
        const json games = data.is_object() ? data.value("games", json::object()) : json::object();
        if (games.is_object())
            for (const auto& [game, info] : games.items()) {
                const json names = info.is_object() ? info.value("item_name_to_id", json()) : json();
                if (!names.is_object()) continue;
                auto& table = item_names_[game];
                table.clear();
                for (const auto& [name, id] : names.items())
                    if (is_int(id)) table[id.get<long long>()] = name;
            }
    } else if (cmd == "Bounced" && options_["death_link"] != 0) {
        const json tags = packet.value("tags", json::array());
        if (tags.is_array() && std::find(tags.begin(), tags.end(), json("DeathLink")) != tags.end()) {
            const json data = packet.value("data", json::object());
            const json stamp = data.is_object() ? data.value("time", json()) : json();
            if (stamp.is_number() && !stamp.is_boolean() && stamp.get<double>() != last_death_) {
                // The event's identity survives repeated snapshots and keeps our own bounce out.
                const json event{{"time", stamp},
                                 {"source", text_of(data.value("source", json("")))},
                                 {"cause", text_of(data.value("cause", json("")))}};
                if (std::find(deaths_.begin(), deaths_.end(), event) == deaths_.end()) {
                    deaths_.push_back(event);
                    if (deaths_.size() > 32) deaths_.erase(deaths_.begin(), deaths_.end() - 32);
                }
            }
        }
    }
    return {};
}

std::vector<json> Session::game_event(const json& event) {
    if (!connected_ || !synced_ || !event.is_object() || event.value("identity", json()) != identity_) return {};
    ++version_;
    const json kind = event.value("type", json());
    if (kind == "checks") {
        const json locations = event.value("locations", json::array());
        if (!locations.is_array()) fail("Malformed game location checks");
        std::set<long long> found;
        for (const json& location : locations) {
            if (!is_int(location)) fail("Malformed game location checks");
            found.insert(location.get<long long>());
        }
        for (long long location : found)
            if (!active_.count(location)) fail("Game submitted a location disabled in this seed");
        pending_.insert(found.begin(), found.end());
        if (found.empty()) return {};
        return {json{{"cmd", "LocationChecks"}, {"locations", sorted(found)}}};
    }
    if (kind == "goal") {
        goal_ = true;
        return {json{{"cmd", "StatusUpdate"}, {"status", 30}}};
    }
    if (kind == "death" && options_["death_link"] != 0) {
        const json id = event.value("event_id", json());
        if (id.is_null() || id.dump() == last_native_death_) return {};
        last_native_death_ = id.dump();
        last_death_ = now_seconds();
        return {json{{"cmd", "Bounce"},
                     {"tags", {"DeathLink"}},
                     {"data", {{"time", last_death_}, {"source", slot_}, {"cause", slot_ + " ran out of Nanotech."}}}}};
    }
    return {};
}
}  // namespace rac2ap
