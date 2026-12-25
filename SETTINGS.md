# Original YAML settings

USA v1.01 and PAL SCES_516.07 share the same YAML template. All 15 scalar game options retain upstream defaults, ranges and generation rules. All are transported in native slot data. Native behavior below requires experimental gameplay on an API 1.40 host; implementation does not establish full playthrough parity.

| YAML setting | Implementation |
|---|---|
| death_link | Native death edge reporting, incoming deaths and saved incoming-event deduplication |
| starting_weapons | Original four selection modes; native delivery through indexed starting-item history |
| randomize_megacorp_vendor | Original pool; a planet's checks are for sale at every planet's vendor once that planet is on the ship's map (its coordinates received, or you are on it), an open vendor at once; then ammo in the same list, and base weapon prices |
| randomize_gadgetron_vendor | Original pool plus independent purchases, for sale once Barlow is on the ship's map; then ammo in the same list |
| randomize_armor_vendor | The four armors as items (the best received worn) and four slots at the armor vendors, each for sale once the planet that starts selling its armor is on the ship's map; the 1,000,000 bolt slot never holds a progression item |
| progressive_armor | With randomize_armor_vendor: four Armor Upgrades in the pool in place of the four armors, each giving the armor after the one worn; an upgrade in an armor vendor's slot shows that next armor's model, icon and description |
| exclude_very_expensive_items | Original RYNO II/Zodiac placement rules |
| skip_wupash_nebula | Native completion flag before travel |
| enable_bolt_multiplier | Native kill reward callback temporarily enables the multiplier outside NG+ |
| no_revisit_reward_change | Mod-owned query level-data override retains base bolt and XP rewards |
| no_kill_reward_degradation | Native repeated-kill scale table set to 100% |
| no_arena_reward_degradation | Native arena experience caps (per challenge) raised so kills never give less, and their base experience raised to the planet's other enemies' |
| challenge_mode_bolt_rewards | Arena prizes (Arena_Prize) and the levels' hoverbike race and spaceship challenge prize tables, and the bolts Tabora's and Grelbin's Mystics pay for crystals and moonstones, ten times the game's while its challenge mode flag is off |
| pack_size_platinum_bolts | Platinum bolts per Platinum Bolt item (1..40, default 1); at 1 the pool has the game's 40, above it 1 + 60 / size of them, rounded up, and Bolt Packs in the places left over |
| free_challenge_selection | Mod-owned query arena, hoverbike and spaceship menu/input overrides |
| nanotech_xp_multiplier | Original inverse scaling of health XP requirements (20..600%, default 100) |
| weapon_xp_multiplier | Original inverse scaling of weapon XP requirements (30..600%, default 100) |
| extra_spaceship_challenge_locations | Original nine optional checks and native mission-flag scanning |
| extend_weapon_progression | Extended upgrade thresholds and native level-up calls with the game's upgrade message (RaC1 weapons' third versions their own text); red experience bars while a version has experience to reach (Item_Colors); Walloper and Decoy XP handling |
| first_person_mode_glitch_in_logic | Original disabled/easy/medium/hard access rules; native extras menu available outside NG+ |

Archipelago common options, including start_inventory_from_pool, accessibility, item links, excluded locations and starting hints, retain framework processing. Starting items are included in the native receipt stream. Launcher settings control only the bridge and experimental activation.
