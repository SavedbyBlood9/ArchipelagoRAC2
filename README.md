# ArchipelagoRAC2 0.7.3 (API preview)

Archipelago multiworld for Going Commando USA v1.01 and v2.00 and Locked & Loaded PAL SCES_516.07 on OpenRAC. Original APRac2 game identity, item/location IDs, YAML options and access logic are retained.

**The mod connects to the Archipelago room itself** (from 0.7.0): set its Server, Slot name and Password settings in the OpenRAC launcher, as for the Ratchet & Clank Archipelago mod. No separate Python client runs.

This version moves the twenty private gameplay overrides into mod-owned decisions using the proposed OpenRAC gameplay-query API 1.40. It uses generic SDK hook names and no activation bytes, private packaging aliases, generated game-function bodies or host-patch installer.

**API 1.40 and the hooks this build needs are in OpenRAC's dev launcher (`v1.1.1-dev.1291` and later) but not yet in a stable release.** Until OpenRAC publishes them, use the dev launcher or a host built from `develop`. Once released, the same mod runs on a stock OpenRAC without a separate APRac2 host patch. The released v0.4.0 remains a separate legacy custom-host build.

The mod's id is `archipelago-rac2` from 0.5.0 on (0.4.0 and earlier were `aprac2-openrac-dev`). The launcher treats it as a new mod: remove the old one, and set its settings again.

Based on [evilwb/APRac2 by Will Becker](https://github.com/evilwb/APRac2), using [OpenRAC](https://github.com/OpenRAC/OpenRAC). Original copyright and MIT notices are retained. See CREDITS.md and GAMEPLAY_QUERIES.md.

What every check needs, planet by planet and at each First Person Mode Glitch In Logic level, is in [LOGIC.md](LOGIC.md). It is generated from the APWorld's rules by `tools/generate_logic_doc.py --archipelago <Archipelago checkout>`, and `tools/test_world.py` fails when it is out of date.

## Setup

1. Install the supplied APWorld with Archipelago 0.6.7+ in `custom_worlds`, replacing the original APRac2 APWorld (both register the same game). Generate a native seed with the YAML template.
2. Use an OpenRAC host with the generic inventory/story hooks and gameplay queries (API 1.40). The preview integration is documented in API_REQUIREMENTS.md. Do not run the old host patcher on it.
3. Install the native archive. In its settings, set **Server** to the room's address as its page shows it (`archipelago.gg:38281`: `wss://` is tried first, then `ws://`; or say `ws://` or `wss://` to use only that), **Slot name** to the name in your YAML (by default the launcher's Multiplayer name), and **Password** if the room has one. **Experimental native gameplay** is on by default; off, the mod only checks the connection and the game plays unchanged. Wait for the mod to say it is connected before starting a new campaign. Keep separate cards; existing unbound or wrong-seed saves are rejected.

The mod keeps its connection while you play and reconnects by itself, every 3 seconds, when it drops. If the room refuses the slot (a wrong name, password or seed), the game log says why and the mod stops trying until the game restarts. Gameplay settings come from the generated YAML. Passwords are not included in seed files or the game's state.

Settings from 0.6.x (`bridge_port`, `bridge_token`) are no longer used.

The campaign starts at Ship Shack. Holding L1+R1+L2+R2 and pressing Start (the **Ship Shack buttons** setting, as the item randomizer's; Off turns it off) and the shortcut menu request return travel. Randomized vendors list their items for sale and then the ammo, in one list. With **Randomize Armor Vendor** the armor vendors sell four of the seed's items, each with its own name, icon and model, once you have the coordinates of the planet that starts selling that armor (Dobbo, Boldan, Snivelak, Grelbin); the 1,000,000 bolt slot never holds an item needed to finish. The best armor you have received is worn at once (with **Progressive Armor**, four Armor Upgrades take the armors' place, each giving you the next one), and Ratchet's look changes at the next level or when you leave the armor vendor. With **Show what locations give** on (the default), a vendor's slot under the cursor, an NPC's sale, a spaceship challenge's and a hoverbike race's reward line (races 2 to 5 with **Extra Hoverbike Race Locations**), an arena challenge's "Prize:" line (with **Extra Arena Challenge Locations**, which also lets every arena challenge be chosen from the start, the New Game+ ones aside), and the Giant Clank pads', the Jamming Array portal's Dobbo's Facility Terminal's, Notak's worker bots', Joba's Shady Salesman's, Damosel's Hypnotist's, Aranos Prison's plumber's and Todano's trader's prompts, and the arenas' challenge titles name the location's scouted item (another player's as "Item (Player)"); the mod asks the room for the item and player names. Checks survive disconnection in save metadata and resend on reconnect; save rollback also rolls back consumable receipt history.

With **Reward models** on (the default), the Platinum Bolt, Nanotech Boost, gadget, apartment, Hypnomatic Part and wrench-upgrade pickups and the Megacorp and Gadgetron vendors' menus show the model of what their location gives; another player's item is a multicoloured Platinum Bolt. A Platinum Bolt of this game's at a bolt keeps the game's own. The models are the item randomizer's (openrac-mods, `src/reward_models/` here) and are made from your own game data and never shipped, by the generator that comes with the mod (`ui/tools/reward_models` in its folder; `tools/reward_models` here). It needs nothing beyond the OpenRAC launcher; once, from the installed mod's folder (`%USERPROFILE%\OpenRAC\active\rac2\data\plugins\archipelago-rac2`), run in PowerShell

```powershell
& "$env:LOCALAPPDATA\OpenRAC Launcher\openrac\python\python.exe" ui\tools\reward_models\generate.py --levels "$env:USERPROFILE\OpenRAC\active\rac2\data\port\ntsc" --iso "$env:USERPROFILE\OpenRAC\active\rac2\data\iso_data\rac2\disc.iso" --extractor "$env:LOCALAPPDATA\OpenRAC Launcher\openrac\extractor" --output reward-models
```

then reload the mod. You only do this once: the mod keeps a copy of the models in its data folder, which its updates leave alone, and copies them back after an update (models generated by an older version are kept too, and if an update took them before a copy was made, they come back from the launcher's copy of the mod's previous folder). Until then, or with the option off, the game's own models stay (the log says how to make them). It changes only what is drawn: not the seed, the items or the checks.

With **Item puzzles win when started** on (off by default), an Electrolyzer or Infiltrator puzzle you start (Triangle at it) is won at once, as if you had played it (what it opens opens, and it is saved); nothing is solved before you start it.

## Local preview helper

Use the matching API-preview graphical host and extracted assets:

```powershell
python tools/play_local.py --region pal --host PATH_TO_API40_EXE --data-root PATH_TO_PAL_DATA --server wss://archipelago.gg:PORT --slot YourSlotName
```

Use `--region ntsc` for USA v1.01 and `--region ntsc2` for USA v2.00 (both are `SCUS_972.68`; with `auto`, an extracted `port/ntsc2` and no `port/ntsc` means v2.00). The development workspace also has default host/data paths. API-preview cards, settings and logs stay under `local-play/api40/`; installed launcher files and existing cards are not replaced. No custom host executable or game assets are distributed.

## Build and package

The client builds on Windows, Linux, macOS and Android (Winsock on Windows, POSIX sockets elsewhere: `src/net.hpp`). With CMake, Ninja, Python and a C++17 compiler (on Windows, a Visual Studio tools prompt):

```powershell
python tools/fetch_sdk.py   # the SDK sdk.lock pins, into .sdk/ (once OpenRAC releases SDK 1.40)
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
# or, until then, against a checkout of OpenRAC's develop branch:
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DOPENRAC_SDK=C:/path/to/OpenRAC/sdk
cmake --build build
ctest --test-dir build --output-on-failure
python -m unittest discover -s tests -v
python tools/test_world.py --archipelago C:/path/to/Archipelago --deps C:/path/to/dependencies
python tools/package_apworld.py
python tools/package_native_mod.py --sdk C:/path/to/OpenRAC/sdk --input build/package/aprac2_client --output dist
```

The archive is `archipelago-rac2-<version>-<platform>.zip`, the name the launcher and the OpenRAC mod index look for. `-DAPRAC2_PROBE=ON` also builds the development probe (`aprac2-openrac-probe`), which releases leave out.

A tag `v<version>` makes the workflow (`.github/workflows/build.yml`) build and test the client on Windows, Linux and macOS, build it for Android, and publish every platform's archive, the APWorld, the YAML template and `SHA256SUMS` as a pre-release. Every push and pull request is built and tested too. Until OpenRAC releases Mod SDK 1.40, the workflow builds against OpenRAC's own `sdk/` at the commit its dev launcher was built from (`OPENRAC_REF` in the workflow), so releases match that dev build.

Packaging uses the SDK's standard bindings and byte-verifies the original APRac2 MIT notice as LICENSE.APRac2. Mod and world code is MIT; nlohmann/json is MIT; mbedTLS (TLS for `wss://`, fetched at build time and linked in) is Apache-2.0. The proposed OpenRAC query integration is maintained separately under OpenRAC's licenses. No retail code or assets are bundled.

## Discs

The mod's facts are USA v1.01 addresses. On PAL and USA v2.00 it translates each one through that disc's boot-program moves, generated from OpenRAC's `port/game/rac2-<disc>/release/data_moves.tsv` by `tools/generate_disc_profiles.py <OpenRAC checkout>` into `src/pal_boot_moves.hpp` and `src/ntsc2_boot_moves.hpp` (checked in, from OpenRAC `b005a7b`). Every address the mod reads or writes is in a mapped range on both. All 32 hook points and the 20 gameplay query points exist on all three discs. A seed lists the discs it was made for (`supported_discs`); seeds from before v2.00 list only `ntsc` and `pal`, which the mod does not enforce, so they play on v2.00 too.

Full campaign and real multiworld completion remain experimental. Current and historical validation are distinguished in VALIDATION.md.
