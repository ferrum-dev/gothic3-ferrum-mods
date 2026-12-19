# ItemMapCPFix — the ItemMap (U) map no longer switches itself off with Community Patch 1.75 (Gothic 3)

**Version {{VERSION}}** · author: {{AUTHOR}} · developed with the help of Claude Opus 5.5 (Anthropic) · license GPL-3.0-or-later

*Русская версия: README_RU.md.*

**Symptom:** with ItemMap and Community Patch 1.75, the U map works for a while and then simply stops opening until the game is restarted. Nothing is logged.

**Cause:** Community Patch 1.75 added code to the text drawing function of GUI.dll. That code recognises its intended caller by the **low 16 bits** of a return address only. ItemMap draws its marker labels through the same function, and there the checked stack slot holds a screen coordinate (a float). About once in 65536 frames its low 16 bits happen to match, the CP code follows garbage pointers and faults, and ItemMap counts the fault. After 3 faults ItemMap switches itself off for the rest of the session.

**Fix:** in memory only, the CP test is replaced by an exact one: it compares the **full** return address. CP's real caller still gets the same CP behaviour; a stack value that is not a code address (ItemMap's float) is ignored. If GUI.dll does not contain the expected CP 1.75 bytes, nothing is changed.

## Requirements

- Gothic 3 with **Community Patch 1.75** (tested on CP 1.75.14).
- **ItemMap** (Script_ItemMap.dll 1.9, as in Union+ 1.8.2). Without ItemMap the fix does no harm, but it is not needed.

## Installation

### Option A. Union+ (UnionStarter)

1. Copy everything inside the archive's `Union+` folder into your UnionStarter folder (e.g. `Gothic 3\Union+ v1.8.2\`) and let Windows merge the folders. This puts the mod into `Mods\Script_ItemMapCPFix`.
2. Start UnionStarter, tick **ItemMapCPFix** (category Patches; it requires ItemMap) and install the mods as usual.

### Option B. Manual

Copy `Manual\scripts\Script_ItemMapCPFix.dll` into `Gothic 3\scripts\`.

### Removal

Union+: untick the mod and reinstall. Manual: delete `scripts\Script_ItemMapCPFix.dll` (and `ItemMapCPFix.log`). No settings, nothing in savegames.

## Compatibility

- **Tested personally by the author in December 2026 on the Zliden Mod Pack** (Union+ 1.8.2, Community Patch 1.75.14, ItemMap 1.9, about 40 script mods).
- **No warranty:** the author has checked the mod only in the author's own game. Bugs are possible, and it has not been tested on other people's setups. Installation through Union+ 1.8.2 (UnionStarter) was checked by the author on 19 December 2026 on the Zliden Mod Pack. Make a save before installing.
- **No support:** the author made this mod for personal use and will not maintain or update it. If it is useful to you, use it however you like.
- The U map can also stop working for another reason: a very long session exhausts the game's 32-bit address space and the map picture cannot be loaded (icons without a background). Save and restart normally in that case.

## Troubleshooting

Open `Gothic 3\ItemMapCPFix.log` (rewritten at each game start).

| Log line | Meaning |
|----------|---------|
| `... now compares the full address` | Fix active |
| `GUI.dll+52E6C does not contain the expected CP 1.75 code` | Other CP version or another mod: nothing changed |
| `prevented a false CP match` | A fault that would have counted against ItemMap was avoided |

## Permissions

**You may use this mod however you like, without asking:** include it in mod packs and collections (Union+ included), upload it to other sites, translate it, change it, take parts of the code for your own mods, fork it. Credit is welcome but not required.

The only condition comes from the GPL licence of the Gothic 3 SDK, which is built into the DLL: if you publish a **changed DLL**, publish its source code as well (under GPL-3.0-or-later). Unchanged copies need nothing at all.

## License and credits

- Licensed under the **GNU GPL v3.0 or later** (`LICENSE`); source code in the `Source` folder.
- Developed by {{AUTHOR}} with the help of **Claude Opus 5.5** (Anthropic AI model): diagnosis, disassembly, code, tests and texts were produced in AI-assisted sessions and checked in the game by the author.
- [Gothic 3 SDK](https://github.com/georgeto/gothic3sdk) © Georgeto, GPL-3.0. Third-party libraries inside the DLL: `THIRD-PARTY-NOTICES.txt`.
- The authors of ItemMap (fyryNy, Qantax), the Community Patch Team, the authors of Union+ / UnionStarter.
- Gothic 3 © Piranha Bytes / THQ Nordic. This is an unofficial fan modification.
