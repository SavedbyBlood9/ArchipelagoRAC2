/* SPDX-License-Identifier: MIT */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../src/reward_models/reward_models.h"
static unsigned char memory[0x2000000];
static int result_item = 0, level = 3, slot_calls, clears, preview_calls, preview_item,
           preview_ammo;
static int missing_assets, warnings, status_calls, list_calls;

static void log_message(openrac_mod* m, int level, const char* text) {
    (void)m;
    (void)level;
    assert(strstr(text, "generate.py"));
    ++warnings;
}

static openrac_moby object;
static openrac_moby_model captured;
static openrac_moby_model armor_model[3]; /* classes 0, 1290 and 2675: the armor vendor's preview */

static uint32_t identity(void* context, uint32_t a) {
    (void)context;
    return a;
}

static int resolve(void* context, int kind, int planet, int key) {
    (void)context;
    (void)kind;
    (void)planet;
    (void)key;
    return result_item;
}

static int status(openrac_play_status* s) {
    ++status_calls;
    s->phase = OPENRAC_PLAY_PLAYING;
    s->level = level;
    s->loads = 1;
    return 0;
}

static int list(openrac_moby* out, int size) {
    ++list_calls;
    assert(size >= 1);
    out[0] = object;
    return 1;
}

static int model(openrac_mod* m, const char* path) {
    (void)m;
    assert(strstr(path, "reward-models/") == path);
    return missing_assets ? -1 : 7;
}

static int slot(openrac_mod* m, int index, const openrac_moby_model* value) {
    (void)m;
    assert(index == 0);

    if (value->model < 0) {
        ++clears;
    } else {
        ++slot_calls;
        captured = *value;
    }

    return 0;
}

static int class_model(openrac_mod* m, int cls, uint32_t scope, const openrac_moby_model* value) {
    (void)m;
    assert(scope == OPENRAC_MODEL_MENU);
    assert(cls == 3291 || cls == 0 || cls == 1290 || cls == 2675);

    if (cls != 3291) {
        armor_model[cls == 0 ? 0 : cls == 1290 ? 1 : 2] = *value;
    }

    return 0;
}

static void preview(void) {
    ++preview_calls;
    preview_item = rm_read(0x21F240 + 0x140);
    preview_ammo = rm_read(0x21F240 + 0x144);
}

/* What the game's list draws for each row: its record's icon and colour, and the id it saw. */
static int drawn_icon[8], drawn_color[8], drawn_id[8];

static void draw(void) {
    int i, n = rm_read(0x21F240 + 0x740);

    for (i = 0; i < n && i < 8; ++i) {
        const int id = rm_read(0x21F240 + 0x140 + i * 0x18);
        const uint32_t record = 0x239BA0u + memory[0x139568 + id] * 0xE0u;
        uint16_t icon;
        memcpy(&icon, memory + record + 0x3c, 2);
        drawn_id[i] = id;
        drawn_icon[i] = icon;
        drawn_color[i] = memory[record + 4];
    }
}

static int hook(openrac_mod* m, const char* name, const char* sig, void* fn, void** original) {
    (void)m;
    (void)sig;
    (void)fn;

    if (strstr(name, "preview")) {
        *original = (void*)preview;
    } else {
        *original = (void*)draw;
    }

    return 0;
}

static int boundary(openrac_mod* m, openrac_tick_boundary_fn fn, void* user) {
    (void)m;
    (void)fn;
    (void)user;
    return 0;
}

int main(void) {
    openrac_api api;
    openrac_moby_model a, b;
    unsigned i;
    int before;
    memset(&api, 0, sizeof api);
    api.size = sizeof api;
    api.memory = memory;
    api.play_status = status;
    api.moby_list = list;
    api.model_create = model;
    api.moby_model_slot = slot;
    api.moby_model_class = class_model;
    api.hook = hook;
    api.on_tick_boundary = boundary;
    api.log = log_message;
    assert(rm_install(&api, NULL, NULL, resolve, identity) == 0);
    memset(&object, 0, sizeof object);
    object.slot = 0;
    object.key = 427;
    object.oclass = 3543;
    object.scale = .02348901704f;
    rm_write(0x1B1B5C, 0x500000);
    rm_write(0x500068, 0x510000);
    /* Off: no replacement or gameplay mutation. On: Swingshot and Grindboots have independent calibration. */
    rm_boundary(NULL, 0);
    assert(slot_calls == 0 && status_calls == 0 && list_calls == 0);
    rm.enabled = 1;
    rm_boundary(NULL, 0);
    assert(slot_calls == 1);
    a = captured;
    object.key = 472;
    object.oclass = 3544;
    rm_boundary(NULL, 0);
    assert(slot_calls == 2);
    b = captured;
    assert(memcmp(a.matrix, b.matrix, sizeof a.matrix) != 0);
    /* The duplicate original boot is suppressed only through its draw matrix. */
    object.key = 476;
    rm_boundary(NULL, 0);

    for (i = 0; i < 15; ++i) {
        assert(captured.matrix[i] == 0);
    }

    assert(captured.matrix[15] == 1);
    before = clears;
    rm.enabled = 0;
    rm_boundary(NULL, 0);
    assert(clears == before + 1);
    {
        const int statuses = status_calls, lists = list_calls;
        rm_boundary(NULL, 0);
        assert(clears == before + 1 && status_calls == statuses && list_calls == lists);
    }
    /* The vendor's list: a weapon's slot shows its reward's icon, and its ammo's row, which the game draws
     * from the same record, the weapon's own; the list and the records are as they were afterwards. */
    {
        static unsigned char kept[0x100000];
        const uint32_t root = 0x21F240, table = 0x239BA0;
        const int rows[4][2] = {{23, 0}, {23, 1}, {26, 0}, {12, 1}};
        const int saved_item = result_item;
        rm.enabled = 1;
        memcpy(kept, memory + 0x139000, sizeof kept);
        for (i = 0; i < 56; ++i) {
            const uint16_t icon = (uint16_t)(1000 + i);
            memory[0x139568 + i] = (unsigned char)i;
            memcpy(memory + table + i * 0xE0 + 0x3c, &icon, 2);
            memory[table + i * 0xE0 + 4] = 1;
        }
        memory[0x139568 + 23] = 0x57; /* a later version of it */
        memory[table + 0x57 * 0xE0 + 0x3c] = 0x34;
        memory[table + 0x57 * 0xE0 + 0x3d] = 0x12;
        memory[table + 0x57 * 0xE0 + 4] = 2;
        rm_write(0x1A8BB0, 5);
        rm_write(root + 0x50, 0);
        rm_write(root + 0x740, 4);
        for (i = 0; i < 4; ++i) {
            memset(memory + root + 0x140 + i * 0x18, 0, 0x18);
            rm_write(root + 0x140 + i * 0x18, rows[i][0]);
            rm_write(root + 0x144 + i * 0x18, rows[i][1]);
        }
        result_item = 10;
        {
            static unsigned char was[0x40000];
            memcpy(was, memory + root, sizeof was);
            rm_draw();
            assert(memcmp(was, memory + root, sizeof was) == 0);
        }
        assert(drawn_icon[0] == (uint16_t)rm_items[10].icon && drawn_color[0] == 2 && drawn_id[0] != 23);
        assert(drawn_icon[1] == 0x1234 && drawn_color[1] == 2 && drawn_id[1] == 23);
        assert(drawn_icon[2] == (uint16_t)rm_items[10].icon && drawn_id[2] == 26);
        assert(drawn_icon[3] == 1012 && drawn_id[3] == 12);
        memcpy(memory + 0x139000, kept, sizeof kept);
        memset(memory + table, 0, 0x100 * 0xE0);
        rm_write(0x1A8BB0, 0);
        rm_write(root + 0x740, 0);
        result_item = saved_item;
    }
    /* Native Platinum Bolt rewards keep their unmodified original; other rewards override them. */
    rm.enabled = 1;
    object.oclass = 1134;
    object.key = 2;
    level = 1;
    rm_write(0x510000, 1);
    result_item = 18;
    before = slot_calls;
    rm_boundary(NULL, 0);
    assert(slot_calls == before);
    result_item = 10;
    rm_boundary(NULL, 0);
    assert(slot_calls == before + 1);
    result_item = -1;
    before = clears;
    rm_boundary(NULL, 0);
    assert(clears == before + 1);
    /* Same desired world pose regardless of the carrier's native rotation/scale. */
    result_item = 10;
    object.scale = .21f;
    object.rotation[0] = .3f;
    object.rotation[1] = -.5f;
    object.rotation[2] = .8f;
    rm_matrix(&a, 10, 5, &object);
    {
        float rotation[9];
        rm_rotation(rotation, .3f, -.5f, .8f);
        object.scale = .02348901704f;
        memset(object.rotation, 0, sizeof object.rotation);
        rm_matrix(&b, 10, 5, &object);

        for (int col = 0; col < 3; ++col) {
            for (int row = 0; row < 3; ++row) {
                float v = 0;

                for (int k = 0; k < 3; ++k) {
                    v += rotation[k * 3 + row] * a.matrix[col * 4 + k] * .21f;
                }

                assert(fabsf(v - b.matrix[col * 4 + row] * .02348901704f) < .0001f);
            }
        }
    }
    /* A reward weapon is the mod's model too, with its adjustment, in the preview of the ammunition
     * model; the row is the slot weapon's again at once (its price, purchase and texts). */
    rm_write(0x1A8BB0, 5);
    rm_write(0x21F240 + 0x740, 1);
    rm_write(0x21F240 + 0x80, 0);
    rm_write(0x21F240 + 0x140, 30);
    rm_write(0x21F240 + 0x144, 0);
    result_item = 28;
    rm_preview();
    assert(preview_item == 30 && preview_ammo == 1 && rm.menu_custom);
    assert(rm_read(0x21F240 + 0x140) == 30 && rm_read(0x21F240 + 0x144) == 0);
    result_item = 0;
    rm_preview();
    assert(preview_ammo == 1 && rm_read(0x21F240 + 0x144) == 0 && rm.menu_custom);
    rm.enabled = 0;
    rm_preview();
    assert(preview_item == 30 && preview_ammo == 0 && !rm.menu_custom);
    /* Missing local assets retain the original vendor and emit one setup message. */
    rm.enabled = 1;
    result_item = 0;
    missing_assets = 1;
    memset(rm.handles, 0xff, sizeof rm.handles);
    rm.asset_warning = 0;
    rm_preview();
    assert(!rm.menu_custom && preview_ammo == 0 && warnings == 1);
    rm_preview();
    assert(warnings == 1);
    missing_assets = 0;
    /* The armor vendor: its row's reward in place of Ratchet, as large as at the weapons' vendor and
     * centred where his picture is, whatever his size and turn; his armor's pieces as nothing. */
    {
        const uint32_t root = 0x21F240, hero = 0x520000;
        const float at[3] = {1.f, 2.f, 3.f}, sphere[3] = {1024.f, 2048.f, 1024.f * 4.f};
        const float scale = .5f, ammo = .02548128180f * 3.5f;
        const int rows[2][3] = {{0xEA93, 25000, 1}, {0xEA96, 1000000, 4}};
        openrac_moby_model weapon;
        int turned;
        memset(rm.handles, 0xff, sizeof rm.handles);
        rm_write(root + 0x50, 3);
        rm_write(root + 0x740, 2);
        rm_write(root + 0x80, 0);
        rm_write(root + 0x2C, (int)hero);
        memcpy(memory + root + 0x140, rows, sizeof rows);
        memcpy(memory + hero, sphere, sizeof sphere);
        memcpy(memory + hero + 0x10, at, sizeof at);
        memcpy(memory + hero + 0x2C, &scale, 4);

        for (turned = 0; turned < 2; ++turned) {
            const float turn = turned ? 1.2f : 0.f, c = cosf(turn), s = sinf(turn);
            float x, y, z, drawn = 0, wanted = 0;
            memcpy(memory + hero + 0xF8, &turn, 4);
            result_item = 28;
            rm_preview();
            assert(rm.menu_custom == 2);
            assert(rm_read(root + 0x140) == 0xEA93 && rm_read(root + 0x144) == 25000); /* the row is kept */
            memset(armor_model, 0, sizeof armor_model);
            rm_boundary(NULL, 0);
            rm_matrix(&weapon, 28, 0, NULL); /* at the same frame of its spin */
            assert(armor_model[0].model >= 0 && armor_model[1].matrix[0] == 0 && armor_model[2].matrix[0] == 0);
            /* A menu matrix is of the class's units; the class's scale is the preview's. */
            for (i = 0; i < 3; ++i) {
                drawn += armor_model[0].matrix[i] * armor_model[0].matrix[i];
                wanted += weapon.matrix[i] * weapon.matrix[i];
            }
            assert(fabsf(sqrtf(drawn) * scale - sqrtf(wanted) * ammo) < 1e-5f);
            /* The middle the weapons' vendor shows at (its class's sphere's) lands on his sphere's. */
            x = armor_model[0].matrix[12] - ammo / scale * weapon.matrix[12];
            y = armor_model[0].matrix[13] - ammo / scale * weapon.matrix[13];
            z = armor_model[0].matrix[14] - ammo / scale * (weapon.matrix[14] - 9.7652f);
            assert(fabsf(at[0] + scale * (c * x - s * y) - 1.f) < 1e-3f);
            assert(fabsf(at[1] + scale * (s * x + c * y) - 2.f) < 1e-3f);
            assert(fabsf(at[2] + scale * z - 4.f) < 1e-3f);
        }

        /* Each armor has a model of its own, with Duraplate's adjustment; its icon the armor's. */
        for (i = 1; i <= 4; ++i) {
            const int item = rm_ap_item(402 + (int)i);
            assert(item >= 100 && rm_items[item].icon == 0xEA92 + i);

            for (before = 0; before < 9; ++before) {
                assert(!memcmp(&rm_adjustments[before][item], &rm_adjustments[before][100], sizeof(RMAdjustment)));
            }

            result_item = item;
            assert(rm_armor_icon(5 - (int)i) == (int)(0xEA92 + i));
        }

        result_item = -1; /* nothing known of the slot: the armor's own icon and picture */
        assert(rm_armor_icon(2) == 0xEA94);
        rm_preview();
        assert(rm.menu_custom == 0 && armor_model[0].model < 0);
        /* Off, the menu left or the setting turned off with a reward up: Ratchet's own again. */
        result_item = 28;
        rm_preview();
        rm_boundary(NULL, 0);
        assert(rm.menu_custom == 2 && armor_model[0].model >= 0);
        rm_write(0x1A8BB0, 0);
        rm_boundary(NULL, 0);
        assert(rm.menu_custom == 0 && armor_model[0].model < 0 && armor_model[1].model < 0);
        rm_write(root + 0x50, 0);
    }
    /* Calibrated upgrade inheritance keeps Heavy Lancer independent and all upgraded meshes distinct. */

    for (i = 0; i < 9; ++i) {
        assert(!memcmp(&rm_adjustments[i][44], &rm_adjustments[i][61], sizeof(RMAdjustment)));
        assert(!memcmp(&rm_adjustments[i][44], &rm_adjustments[i][81], sizeof(RMAdjustment)));
    }

    assert(
        fabsf(rm_adjustments[0][101].size - .239999f) < .00001f
    ); /* Vendor catalog remapped: foreign bolt, not Qwark. */
    assert(fabsf(rm_adjustments[0][99].size - .189998f) < .00001f);
    assert(strcmp(rm_items[34].path, rm_items[44].path) != 0);
    assert(strcmp(rm_items[31].path, rm_items[53].path) != 0);
    assert(
        rm_ap_item(201) == 0 && rm_ap_item(301) == 18 && rm_ap_item(402) == 100
        && rm_ap_item(-1) == -1
    );
    puts(
        "Reward models: on/off cleanup, native vendors, independent apartment profiles, pickup "
        "identity, native-bolt fallback, transform cancellation and upgrade calibration passed."
    );
    return 0;
}
