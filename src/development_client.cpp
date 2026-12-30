// SPDX-License-Identifier: MIT
// Connects the native game to Archipelago. Experimental gameplay requires the patched host.
#include "openrac/mod.hpp"
#include "bridge.hpp"
#include "disc.hpp"
#include "runtime.hpp"
#include <cstdlib>
#include <memory>

namespace {
rac2ap::Bridge bridge;
std::string last;
std::unique_ptr<rac2ap::Runtime> runtime;
void load(openrac::Mod& mod) {
    if (mod.game() != "rac2" || !rac2ap::supported_disc(std::string(mod.version())))
        throw openrac::Error("ArchipelagoRAC2 requires Going Commando USA v1.01 or v2.00, or Locked & Loaded SCES_516.07");
    auto server=mod.setting<std::string>("server");
    auto slot=mod.setting<std::string>("slot");
    if (slot=="${player_name}") {  // the launcher's Multiplayer name, until the player sets a slot
        const char* name=std::getenv("OPENRAC_PLAYER_NAME");
        slot=name?name:"";
    }
    if (server.find_first_not_of(" \t")==std::string::npos || slot.find_first_not_of(" \t")==std::string::npos)
        throw openrac::Error("Set the Server and Slot name settings to your room's address and your slot first");
    if(mod.setting<bool>("enable_gameplay")) {
        runtime=std::make_unique<rac2ap::Runtime>(&mod.api(),mod.handle(),bridge);
        runtime->show_rewards=mod.setting<bool>("show_rewards");
        runtime->boldan_any_hour=mod.setting<bool>("boldan_nanotech_any_hour");
        runtime->reward_models=mod.setting<bool>("reward_models");
        runtime->item_puzzles_on=mod.setting<bool>("item_puzzles");
        runtime->skip_clank_on=mod.setting<bool>("skip_clank_sections");
        runtime->raritanium_multiplier=static_cast<int>(mod.setting<int64_t>("raritanium_multiplier"));
        runtime->arena_rewards_full=mod.setting<bool>("no_arena_reward_degradation");
        runtime->challenge_bolts=mod.setting<bool>("challenge_mode_bolt_rewards");
        runtime->ship_shack_buttons=mod.setting<std::string>("ship_shack_buttons");
        runtime->server_name=server;runtime->slot_name=slot;
        runtime->install();
    }
    bridge.start(server,slot,mod.setting<std::string>("password"));
    last.clear();
    mod.on_frame([&mod,server] {
        if(runtime)return;
        auto state=bridge.snapshot();
        std::string line;
        if (state.is_null()) line="ArchipelagoRAC2: connecting to "+server;
        else if (!state.value("error",std::string{}).empty()) line="ArchipelagoRAC2: "+state["error"].get<std::string>();
        else if (state.value("synced",false)) {
            line="ArchipelagoRAC2: native seed and YAML received. Turn on Experimental native gameplay in the mod's settings to play.";
        } else line="ArchipelagoRAC2: waiting for the Archipelago slot and item synchronization";
        if (line!=last) { mod.info(line); last=line; }
    });
    mod.info(runtime?"ArchipelagoRAC2 experimental native gameplay loaded":"ArchipelagoRAC2 connection validation loaded; gameplay setting is off");
}
}
OPENRAC_MOD_CPP("archipelago-rac2", "0.8.2", load)
extern "C" OPENRAC_MOD_EXPORT void openrac_mod_unload(void) { bridge.stop(); runtime.reset(); }
