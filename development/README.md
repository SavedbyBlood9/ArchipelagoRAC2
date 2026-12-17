# ArchipelagoRAC2 0.7.0 (API preview)

Archipelago multiworld, with its own client, for Going Commando USA v1.01 and v2.00 and Locked & Loaded PAL SCES_516.07. Requires the generic inventory/story hooks and proposed gameplay-query API 1.40. Current stock releases without that integration cannot load this preview.

Gameplay settings and the twenty formerly private override decisions run in the mod. No private activation bytes or host-patch installer are used. Set Server (the room's address, like archipelago.gg:38281), Slot name and Password in the mod's settings and enable experimental gameplay; the mod connects to the room itself. Wait for it to connect before starting a new campaign. Use separate API-preview cards and keep the previous release for rollback.

Reward models (on by default): pickups and the vendors show the model of what their location gives, another player's item as a multicoloured Platinum Bolt, once `tools/reward_models/generate.py` from the source repository has made the models from your own game data into this mod's `reward-models` folder (README.md says how). Until then the game's own models stay.

Based on evilwb/APRac2 by Will Becker. Original MIT notice is bundled verbatim as LICENSE.APRac2; full credits are in README-CREDITS.md. Full campaigns and real multiworld completion remain experimental. See README.md, API_REQUIREMENTS.md and GAMEPLAY_QUERIES.md in the source package.
