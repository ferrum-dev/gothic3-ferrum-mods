# StaleEntityGuard — fewer "ACCESS_VIOLATION" crashes from dead entities (Gothic 3)

**Version {{VERSION}}** · author: {{AUTHOR}} · developed with the help of Claude Opus 5.5 (Anthropic) · license GPL-3.0-or-later

*Русская версия: README_RU.md.*

Gothic 3 sometimes crashes with **"EXCEPTION_ACCESS_VIOLATION in module <UNKNOWN>"** (or in Script.dll / Game.dll / Engine.dll) in combat — typically while killing ghosts or other creatures that vanish on death, or when an arrow or spell flies at a target that has just been removed. The cause is always the same: some code still holds a pointer to an entity the engine has already **deleted**, and calls into its freed memory.

StaleEntityGuard checks those pointers at the five places where the crashes were caught, and gives the caller the engine's own "no entity" answer instead of the dead one:

| Guard | Where | What happened before |
|-------|-------|----------------------|
| proxy | `eCEntityProxy::GetEntity` (Engine.dll) | handed out the cached pointer of a deleted entity — the root of most cases (focus, HUD, scripts of all mods) |
| inline | `Entity::AttachTo` (Script.dll) | script code attached a deleted focus/other entity |
| import | Script_Game.dll's import of `AttachTo` | combat callback `GetCombatMoveLength` used a deleted "other" entity |
| aim | `gCProjectile_PS::Shoot` helper (Game.dll) | a projectile aimed at a deleted target |
| regen | Community Patch potion regeneration (Game.dll) | `SetValue` on a broken attribute |

Every prevented crash is written to `StaleEntityGuard.log` with the caller, so you can see which mod or function asked for the dead entity.

All changes are made **in memory only** — no game file is modified. Before patching, each guard compares the original bytes; if they differ (another game version or another mod patched the same spot), that guard is skipped and the log says so.

## Requirements

- Gothic 3 with **Community Patch 1.75.14** (`Game.dll` 1.75.20108.14). Other versions: the guards whose bytes do not match simply stay off.
- Works with or without Union+.

## Installation

### Option A. Union+ (UnionStarter)

1. Copy everything inside the archive's `Union+` folder into your UnionStarter folder (e.g. `Gothic 3\Union+ v1.8.2\`) and let Windows merge the folders. This puts the mod into `Mods\Script_StaleEntityGuard`.
2. Start UnionStarter, tick **StaleEntityGuard** (category Patches) and install the mods as usual.

### Option B. Manual

Copy `Manual\scripts\Script_StaleEntityGuard.dll` into `Gothic 3\scripts\`.

### Removal

Union+: untick the mod and reinstall. Manual: delete `scripts\Script_StaleEntityGuard.dll` (and `StaleEntityGuard.log`). No settings, nothing in savegames.

## Compatibility

- **Tested personally by the author in December 2026 on the Zliden Mod Pack** (Union+ 1.8.2, TotalRebalance, about 40 script mods). In that setup the crash killing ghosts in Nordmar was reproducible; with the guard thousands of dead-entity requests were nulled and the game kept running.
- **No warranty:** the author has checked the mod only in the author's own game. Bugs are possible, and it has not been tested on other people's setups. Installation through Union+ 1.8.2 (UnionStarter) was checked by the author on 19 December 2026 on the Zliden Mod Pack. Make a save before installing.
- **No support:** the author made this mod for personal use and will not maintain or update it. If it is useful to you, use it however you like.
- If another mod already redirected the same import, the guard chains to it.
- The guard cannot fix crashes with other causes (out of memory, broken assets). Gothic 3 writes its own crash log to `Documents\gothic3\ge3log*.log`.

## Troubleshooting

Open `Gothic 3\StaleEntityGuard.log` (rewritten at each game start).

| Log line | Meaning |
|----------|---------|
| `proxy guard: ... now returns NULL for deleted entities` | proxy guard active (same pattern for `inline`, `aim`, `regen` guards) |
| `... is not the expected code - nothing changed there` | that guard is off (other version or another mod) |
| `prevented a crash: ...` | a crash was avoided; the line names the caller |

## Permissions

**You may use this mod however you like, without asking:** include it in mod packs and collections (Union+ included), upload it to other sites, translate it, change it, take parts of the code for your own mods, fork it. Credit is welcome but not required.

The only condition comes from the GPL licence of the Gothic 3 SDK, which is built into the DLL: if you publish a **changed DLL**, publish its source code as well (under GPL-3.0-or-later). Unchanged copies need nothing at all.

## License and credits

- Licensed under the **GNU GPL v3.0 or later** (`LICENSE`); source code in the `Source` folder.
- Developed by {{AUTHOR}} with the help of **Claude Opus 5.5** (Anthropic AI model): crash-log analysis, disassembly, code, tests and texts were produced in AI-assisted sessions and checked in the game by the author.
- [Gothic 3 SDK](https://github.com/georgeto/gothic3sdk) © Georgeto, GPL-3.0. Third-party libraries inside the DLL: `THIRD-PARTY-NOTICES.txt`.
- The Community Patch Team, the authors of Union+ / UnionStarter.
- Gothic 3 © Piranha Bytes / THQ Nordic. This is an unofficial fan modification.
