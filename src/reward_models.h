// SPDX-License-Identifier: MIT
// The reward models (reward_models/reward_models.h, shared with openrac-mods' item randomizer): the
// model of what a location gives drawn at its pickup and in the vendors' menus. That header is C
// with its state in statics, so it is compiled once, in reward_models.c, and used through these.
#pragma once
#include <stdint.h>

#include "openrac/openrac_mod.h"

#ifdef __cplusplus
extern "C" {
#endif

// A place's reward as the header's catalogue numbers it (rm_items), or -1 for the game's own model.
// kind is the item randomizer's place kind (0 a giver, 1 Endako's direct write, 3 a platinum bolt, 4
// and 5 the Megacorp and Gadgetron vendors' slots, 8 a Nanotech Boost, 9 a wrench seller, 10 a
// Hypnomatic Part, 12 the armor vendor's slot); key the item, the bolt's or boost's byte, the seller, the
// part or the armor.
typedef int (*aprac2_rm_resolve)(void* context, int kind, int level, int key);
// A USA v1.01 address the header reads, as this disc has it in the host's memory.
typedef uint32_t (*aprac2_rm_address)(void* context, uint32_t primary);

// 0 when the models are installed; else the OpenRAC lacks model rendering or the vendor hooks.
int aprac2_rm_install(
    const openrac_api* api, openrac_mod* mod, void* context, aprac2_rm_resolve resolve,
    aprac2_rm_address address
);
// Models drawn (1) or the game's own back (0), each tick.
void aprac2_rm_enable(int on);
// An Archipelago item of this game's (its id in the room) in the catalogue, or -1.
int aprac2_rm_ap_item(int id);
// The icon of the armor vendor's slot of an armor (1 to 4): its reward's, or the armor's own.
int aprac2_rm_armor_icon(int armor);
// Another player's item: the multicoloured Platinum Bolt.
#define APRAC2_RM_OTHER_PLAYER 101

#ifdef __cplusplus
}
#endif
