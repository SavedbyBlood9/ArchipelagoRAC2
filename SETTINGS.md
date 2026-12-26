# Settings

## The YAML's (APRac2's)

The options are APRac2's, as its Options Creator shows them. The room sends them to the mod in the slot data.

| YAML option | In the mod |
|---|---|
| death_link | Deaths sent and received, each once |
| randomize_megacorp_vendor | A planet's checks are for sale at every planet's vendor once that planet is on the ship's map (its coordinates received, or you are on it), then ammo in the same list |
| randomize_gadgetron_vendor | The same for Barlow's Gadgetron vendor |
| skip_wupash_nebula | The Wupash Nebula flight counts as done |
| enable_bolt_multiplier | The bolt multiplier works outside challenge mode |
| no_revisit_reward_change | A planet visited again keeps its first rewards |
| no_kill_reward_degradation | Killing the same enemy again gives as much |
| free_challenge_selection | Every arena, hoverbike and spaceship challenge can be chosen from the start |
| nanotech_xp_multiplier, weapon_xp_multiplier | The experience each level needs, scaled |
| extra_spaceship_challenge_locations | Nine more checks |
| extra_arena_challenge_locations | Twenty more checks; every arena challenge can be chosen from the start with it, the New Game+ ones aside |
| extra_hoverbike_race_locations | Eight more checks |
| extend_weapon_progression | Weapons reach every version by experience |
| victory_conditions | The goal is sent when all of them are met |
| starting_weapons, startable_coords, exclude_very_expensive_items, glitch_logic_difficulty | Used by the generator only |

## The launcher's

These change nothing the seed or its logic depends on: the connection (Server, Slot name, Password), Experimental native gameplay, Show what locations give, Reward models, Ship Shack buttons, Skip Clank sections, Item puzzles win when started, Boldan Nanotech at any hour, Raritanium Multiplier, and two that were options of this repository's old APWorld:

- **Remove Arena Rewards Degradation**: arena kills give as much experience as the planet's other enemies, however many.
- **Challenge Mode Bolt Rewards**: arena, hoverbike and spaceship challenges, and the Mystics on Tabora and Grelbin, pay ten times as many bolts, as in challenge mode.
