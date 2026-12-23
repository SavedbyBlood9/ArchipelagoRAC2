// SPDX-License-Identifier: MIT
#include "reward_models.h"

#include "reward_models/reward_models.h"

int aprac2_rm_install(
    const openrac_api* api, openrac_mod* mod, void* context, aprac2_rm_resolve resolve,
    aprac2_rm_address address
) {
    return rm_install(api, mod, context, resolve, address);
}

void aprac2_rm_enable(int on) {
    rm.enabled = on && rm.ready;
}

int aprac2_rm_armor_icon(int armor) {
    return rm_armor_icon(armor);
}

int aprac2_rm_ap_item(int id) {
    return rm_ap_item(id);
}
