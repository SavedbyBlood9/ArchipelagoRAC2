# ArchipelagoRAC2 credits

ArchipelagoRAC2 is an independent OpenRAC client for **[APRac2](https://github.com/jacobmix/APRac2)**, by **[Will Becker (evilwb)](https://github.com/evilwb/APRac2)**, AmondoVagyok, JacobMIX, Pecomare and contributors. APRac2 is the Archipelago implementation for Going Commando: its APWorld generates the seeds this mod plays, and its item and location definitions, game addresses and client behavior are what this port is made from. Original copyright: Copyright (c) 2024 Will Becker. Its MIT license is retained in `third_party/APRac2-LICENSE.md`. Native release ZIPs also bundle that original notice verbatim as `LICENSE.APRac2`.

**[OpenRAC](https://github.com/OpenRAC/OpenRAC)** provided the native game host and mod SDK. The public gameplay-query integration in OpenRAC is based on **[OpenRAC/rac2-decomp](https://github.com/OpenRAC/rac2-decomp)** and is maintained under OpenRAC's GPL licenses. This mod no longer carries or generates private game-function replacements. OpenRAC's SDK is an external MIT dependency.

Additional project dependencies and references:

- [Archipelago](https://github.com/ArchipelagoMW/Archipelago): multiworld framework and network protocol; external framework dependency.
- [nlohmann/json](https://github.com/nlohmann/json): bundled MIT JSON library; notice retained in `third_party/nlohmann-json-LICENSE.MIT`.
- [OpenRAC mod examples](https://github.com/OpenRAC/openrac-mods): consulted for architecture; no implementation code copied.

Credit for original APRac2 functionality belongs to its upstream contributors. ArchipelagoRAC2 adds the OpenRAC adaptation and is not an official release of those upstream projects. Pinned source revisions are recorded in `sources.lock.json`. Original upstream copyright and license notices are preserved.
