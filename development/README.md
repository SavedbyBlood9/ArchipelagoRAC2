# ArchipelagoRAC2 0.8.2 (API preview)

Archipelago multiworld, with its own client, for Going Commando USA v1.01 and v2.00 and Locked & Loaded PAL SCES_516.07. It plays seeds made with APRac2's `rac2.apworld` (https://github.com/jacobmix/APRac2/releases, v0.6.5), in the place of its PCSX2 client. Requires the generic inventory/story hooks and proposed gameplay-query API 1.40. Current stock releases without that integration cannot load this preview.

Gameplay settings and the twenty formerly private override decisions run in the mod. No private activation bytes or host-patch installer are used. Set Server (the room's address, like archipelago.gg:38281), Slot name and Password in the mod's settings (Experimental native gameplay is on by default; off, the mod only checks the connection); the mod connects to the room itself. Wait for it to connect before starting a new campaign. Use separate API-preview cards and keep the previous release for rollback.

Reward models (on by default): pickups and the vendors show the model of what their location gives, another player's item as a multicoloured Platinum Bolt, once the generator that comes with the mod (`ui/tools/reward_models`) has made the models from your own game data. It needs nothing beyond the OpenRAC launcher. Once, from the installed mod's folder (`%USERPROFILE%\OpenRAC\active\rac2\data\plugins\archipelago-rac2`), run in PowerShell:

```powershell
& "$env:LOCALAPPDATA\OpenRAC Launcher\openrac\python\python.exe" ui\tools\reward_models\generate.py --levels "$env:USERPROFILE\OpenRAC\active\rac2\data\port\ntsc" --iso "$env:USERPROFILE\OpenRAC\active\rac2\data\iso_data\rac2\disc.iso" --extractor "$env:LOCALAPPDATA\OpenRAC Launcher\openrac\extractor" --output reward-models
```

then reload the mod. The mod keeps a copy of the models in its data folder and brings them back after its updates. Until then the game's own models stay.

Item puzzles win when started (off by default): an Electrolyzer or Infiltrator puzzle you start (Triangle at it) is won at once, as if you had played it. Nothing is solved before you start it.

Based on APRac2 by Will Becker (evilwb), JacobMIX and contributors. Original MIT notice is bundled verbatim as LICENSE.APRac2; full credits are in README-CREDITS.md. Full campaigns and real multiworld completion remain experimental. See README.md, API_REQUIREMENTS.md and GAMEPLAY_QUERIES.md in the source package.
