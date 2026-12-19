# AlwaysSteal — pickpocketing always succeeds (Gothic 3)

**Version {{VERSION}}** · author: {{AUTHOR}} · developed with the help of Claude Opus 5.5 (Anthropic) · license GPL-3.0-or-later

*Русская версия: README_RU.md.*

In Community Patch the pickpocket roll is `rand(0..99) <= 85 + Thief/2 - min(NPC level, 50)`: against high-level NPCs a failure is common, and a failure wakes the victim. AlwaysSteal makes the roll **always succeed (100%)**.

It changes **one conditional jump** (`jle` -> `jmp`) in `Script_Game.dll`, **in memory only**: no game file is modified. The place is found by a byte signature; if it is not found exactly once (another version of `Script_Game.dll`), nothing is changed and the log says so. It only changes the chance: you still need the Thief skill/perk required to start pickpocketing, and items the NPC does not carry cannot be stolen.

## Requirements

- Gothic 3 with **Community Patch 1.75.14** (`Script_Game.dll` from it). Other versions: the mod stays off.
- Works with or without Union+. Do not combine with a `Script_Game.dll` already patched in the file (the mod then just reports "already jmp").

## Installation

### Option A. Union+ (UnionStarter)

1. Copy everything inside the archive's `Union+` folder into your UnionStarter folder (e.g. `Gothic 3\Union+ v1.8.2\`) and let Windows merge the folders. This puts the mod into `Mods\Script_AlwaysSteal`.
2. Start UnionStarter, tick **AlwaysSteal** (category Gameplay) and install the mods as usual.

### Option B. Manual

Copy `Manual\scripts\Script_AlwaysSteal.dll` into `Gothic 3\scripts\`.

### Removal

Union+: untick the mod and reinstall. Manual: delete `scripts\Script_AlwaysSteal.dll` (and `AlwaysSteal.log`). No settings, nothing in savegames.

## Compatibility

- **Tested personally by the author in December 2026 on the Zliden Mod Pack** (Union+ 1.8.2, TotalRebalance, about 40 script mods).
- **No warranty:** the author has checked the mod only in the author's own game. Bugs are possible, and it has not been tested on other people's setups. Installation through Union+ 1.8.2 (UnionStarter) was checked by the author on 19 December 2026 on the Zliden Mod Pack. Make a save before installing.
- **No support:** the author made this mod for personal use and will not maintain or update it. If it is useful to you, use it however you like.
- Mods that replace the pickpocket logic themselves (for example Alternative Pickpocketing) can make this mod pointless or stay off.

## Troubleshooting

Open `Gothic 3\AlwaysSteal.log` (rewritten at each game start).

| Log line | Meaning |
|----------|---------|
| `jle -> jmp at +XXXXX - pickpocketing now always succeeds` | active |
| `already jmp ...` | `Script_Game.dll` was patched in the file; nothing to do |
| `not found ... nothing changed` / `found N times` | other version of `Script_Game.dll`, the mod stays off |

## Permissions

**You may use this mod however you like, without asking:** include it in mod packs and collections (Union+ included), upload it to other sites, translate it, change it, take parts of the code for your own mods, fork it. Credit is welcome but not required.

The only condition comes from the GPL licence of the Gothic 3 SDK, which is built into the DLL: if you publish a **changed DLL**, publish its source code as well (under GPL-3.0-or-later). Unchanged copies need nothing at all.

## License and credits

- Licensed under the **GNU GPL v3.0 or later** (`LICENSE`); source code in the `Source` folder.
- Developed by {{AUTHOR}} with the help of **Claude Opus 5.5** (Anthropic AI model): analysis, code, tests and texts were produced in AI-assisted sessions and checked in the game by the author.
