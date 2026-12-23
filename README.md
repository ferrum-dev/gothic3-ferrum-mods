# Gothic 3 script mods by ferrum.dev

*Русская версия: [README_RU.md](README_RU.md).*

Eleven open-source script mods for **Gothic 3** (Community Patch 1.75), built with the
[Gothic 3 SDK](https://github.com/georgeto/gothic3sdk). Every mod is a `scripts\Script_*.dll` plugin: no new game needed,
nothing written to savegames. Every release has a **Union+ / UnionStarter** package (installation checked by the author, see below)
and the files for a manual install.

**Developed with the help of Claude Opus 5.5** (Anthropic AI model; final review with Opus 5.6): reverse engineering, code, tests and texts were
produced in AI-assisted sessions. **Every mod was tested personally by the author in December 2026 on the Zliden Mod Pack**
(Union+ 1.8.2: Community Patch 1.75.14, TotalRebalance, about 40 script mods).

> **No warranty.** The author has checked the mods only in the author's own game. Bugs are possible, and the mods
> have not been tested on other people's setups. Installation through Union+ 1.8.2 (UnionStarter) was checked by
> the author on 19 December 2026 on the Zliden Mod Pack, all eleven mods at once. Make a save before installing.
>
> **No support.** The author made these mods for personal use and will not maintain or update them.
> If they are useful to you, use them however you like.

## Mods

### Quality of life

| Mod | What it does | Version |
|-----|--------------|---------|
| [QuestMarkers](QuestMarkers/package/README.md) | **Quest map (J) and markers in the world**: who to turn finished quests in to right now, quest targets, quests to take, where to find items you look for. Works with quests of other mods. *Interface in Russian.* | 1.13.57 |
| [EscEndDialog](EscEndDialog/package/README.md) | **ESC ends the conversation** (in a submenu: "Back"), exactly like a mouse click. Optional extra exit key. | 1.3.0 |
| [DialogHotkeys](DialogHotkeys/package/README.md) | **Keys 1–9 choose dialogue replies** (NUM 1–9 too), without accidental picks. | 1.0.0 |
| [QuickSleep](QuickSleep/package/README.md) | **One click on a bed = sleep until morning**; Shift for the normal menu. | 1.2.0 |
| [AutoLoad](AutoLoad/package/README.md) | **Straight into your game**: the newest save loads as soon as the main menu appears; hold Shift to stay in the menu. | 1.1.1 |
| [ResistanceHUD](ResistanceHUD/package/README.md) | **Enemy resistances under its health bar** ("Fire ×1.5  Ice: immune"), read from NewBalance's own damage function. Requires NewBalance. | 1.2.0 |

### Gameplay

| Mod | What it does | Version |
|-----|--------------|---------|
| [CompanionGuard](CompanionGuard/package/README.md) | **Companions take less damage, deal more and cannot die** (knock-out instead). Damage factors need NewBalance. | 1.2.2 |
| [AutoSteal](AutoSteal/package/README.md) | **QuickLoot's autoloot robs sleeping NPCs** (Master Thief, sneaking). Requires QuickLoot. | 1.0.2 |
| [AlwaysSteal](AlwaysSteal/package/README.md) | **Pickpocketing always succeeds** (100%, in memory only). | 1.0.1 |

### Fixes

| Mod | What it does | Version |
|-----|--------------|---------|
| [StaleEntityGuard](StaleEntityGuard/package/README.md) | **Fewer "ACCESS_VIOLATION" crashes**: five guards stop the engine and other mods from using entities that were already deleted (ghosts, arrows at vanished targets, focus on dead creatures). | 1.4.1 |
| [ItemMapCPFix](ItemMapCPFix/package/README.md) | **The ItemMap (U) map no longer switches itself off** with Community Patch 1.75. Requires ItemMap. | 1.0.1 |

All mods find the game code they need by its bytes or exports and **switch themselves off with a line in their log**
(`<Mod>.log` in the game folder) instead of crashing when the game or another mod is a different version.

## Download and install

Ready-to-use archives are on the [Releases](../../releases) page:

- `<Mod>-<version>.zip`: everything — Union+ package (copy the contents of `Union+\` into the UnionStarter folder: `Mods\Script_<Mod>`, optional settings tab `Scripts\<Mod>.ini`), manual install (`Manual\`), readmes in English and Russian, full source;
- `<Mod>-<version>-manual.zip`: only the game files (`scripts\`, `Ini\`, `Data\`), to unpack straight into the Gothic 3 folder (also for Vortex).

Each mod's README explains the settings and its log lines.

## Permissions

**Use these mods however you like, without asking:** include them in mod packs (Union+ included), re-upload, translate,
change them, take code for your own mods, fork the repository. Credit is welcome but not required.
The only condition comes from the GPL licence of the Gothic 3 SDK built into the DLLs: if you publish a **changed DLL**,
publish its source code as well (GPL-3.0-or-later).

## Building

Requirements: Visual Studio 2022 Build Tools (MSVC, x86), CMake 3.16+, Git, PowerShell 5.1.

```powershell
powershell -ExecutionPolicy Bypass -File tools\get-sdk.ps1          # Gothic 3 SDK at the tested commit
cmake -S QuestMarkers\mod -B QuestMarkers\mod\build -A Win32         # the same for every <Mod>\mod
cmake --build QuestMarkers\mod\build --config Release
cmake -S StaleEntityGuard -B StaleEntityGuard\build -A Win32         # flat mods: StaleEntityGuard, AlwaysSteal, ItemMapCPFix
cmake --build StaleEntityGuard\build --config Release
```

Tests: `ctest --test-dir <build> -C Release` where the mod registers them, `<Mod>\tests\Test-<Mod>.ps1` (static checks
against a game folder) and `tools\Test-Release.ps1` (checks a built release). Release folders and zips:
`<Mod>\package\build-release.ps1`. Development notes are in `<Mod>\package\DEVELOPMENT.md` (older mods) and in the
comments at the top of every `Script_<Mod>.cpp`.

## Repository layout

```
<Mod>\mod\        DLL source (EscEndDialog\mod\ScriptsMenuApi.h is shared: F10 scripts menu interface)
<Mod>\diag\       diagnostic DLL used while researching (log only; some mods)
<Mod>\tests\      unit tests, static checks, in-game checklist
<Mod>\package\    readmes, ini, Union+ files, build-release.ps1
StaleEntityGuard\, AlwaysSteal\, ItemMapCPFix\   flat layout: sources at the top, tests\, package\
tools\            get-sdk.ps1, Build-ModRelease.ps1, Test-Release.ps1
diagnostics\      diagnostic DLLs ItemMapDiag and QuestMarkersDiag (log only, no releases)
unreleased\       one-off fixes for the author's game: MemReserve, LagoSlavesFix, KnightFactionFix (no releases)
dev-history\      work log, changes to the author's game, QuestMarkers commit history, research (in Russian)
```

## License

GPL-3.0-or-later (see [LICENSE](LICENSE)), like the Gothic 3 SDK. Third-party libraries:
[THIRD-PARTY-NOTICES.txt](THIRD-PARTY-NOTICES.txt).
Gothic 3 © Piranha Bytes / THQ Nordic. These are unofficial fan modifications and contain no game files.
