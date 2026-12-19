# AutoLoad — straight into your game: the last save loads at start (Gothic 3)

**Version {{VERSION}}** · author: {{AUTHOR}} · developed with the help of Claude Opus 5.5 (Anthropic) · license GPL-3.0-or-later

*Русская версия: README_RU.md.*

Saves time every time you start the game: as soon as the main menu appears, AutoLoad loads your **newest save** by itself — no clicking through Load and searching the list. Want the menu instead (new game, other save, options)? Hold **Shift** while the menu appears.

It calls the game's own load function (the one Quick Load and the Load page use), so loading is exactly the same as by hand. The function is found by its code and log string in Game.dll, not by a fixed address. If it is not found, the mod does nothing and says why in `AutoLoad.log`.

## Requirements

- Gothic 3 with **Community Patch 1.75** (tested on CP 1.75.14).
- Optional: Union+ (UnionStarter).
- Tip: to skip the intro videos as well, empty the file `Ini\logo.ini` (keep a copy).

## Installation

### Option A. Union+ (UnionStarter)

1. Copy everything inside the archive's `Union+` folder into your UnionStarter folder (e.g. `Gothic 3\Union+ v1.8.2\`) and let Windows merge the folders. `Mods\Script_AutoLoad` is the mod; `Scripts\AutoLoad.ini` is optional and adds the mod's settings tab on UnionStarter's Scripts page.
2. Start UnionStarter, tick **AutoLoad** (category Gameplay) and install the mods as usual.

### Option B. Manual

Copy the contents of the `Manual` folder into the game folder:

```
Gothic 3\scripts\Script_AutoLoad.dll
Gothic 3\Ini\AutoLoad.ini
```

### Removal

Union+: untick the mod and reinstall. Manual: delete `scripts\Script_AutoLoad.dll` (and `Ini\AutoLoad.ini`, `AutoLoad.log`).

## Settings

`Gothic 3\Ini\AutoLoad.ini`:

```ini
[Main]
Enabled=true
Save=Latest        ; Latest = newest save, QuickSave, or a save's base name, e.g. G3_World_01_0554
DelayFrames=30     ; frames the main menu must be up before loading (30 = about half a second)
BypassKey=Shift    ; hold to stay in the main menu: Shift / Ctrl / Alt
```

Saves are searched in the game's `Save` folder and in `Documents\gothic3`.

## Compatibility

- **Tested personally by the author in December 2026 on the Zliden Mod Pack** (Union+ 1.8.2, about 40 script mods): the save loads about 9 s after the first frame; holding Shift at start keeps the main menu.
- **No warranty:** the author has checked the mod only in the author's own game. Bugs are possible, and it has not been tested on other people's setups. Installation through Union+ 1.8.2 (UnionStarter) was checked by the author on 19 December 2026 on the Zliden Mod Pack. Make a save before installing.
- **No support:** the author made this mod for personal use and will not maintain or update it. If it is useful to you, use it however you like.
- A refused load (e.g. the menu was not ready) is retried up to 5 times; the game itself refuses before changing anything.

## Troubleshooting

`Gothic 3\AutoLoad.log`: `find: LoadGame = Game.dll+0x...` means the function was found; `LoadGame('name') -> ...` shows the result; `save: no saves in ...` means no save was found.

## Permissions

**You may use this mod however you like, without asking:** include it in mod packs and collections (Union+ included), upload it to other sites, translate it, change it, take parts of the code for your own mods, fork it. Credit is welcome but not required.

The only condition comes from the GPL licence of the Gothic 3 SDK, which is built into the DLL: if you publish a **changed DLL**, publish its source code as well (under GPL-3.0-or-later). Unchanged copies need nothing at all.

## License and credits

- Licensed under the **GNU GPL v3.0 or later** (`LICENSE`); source code in the `Source` folder.
- Developed by {{AUTHOR}} with the help of **Claude Opus 5.5** (Anthropic AI model): disassembly, code and texts were produced in AI-assisted sessions and checked in the game by the author.
- [Gothic 3 SDK](https://github.com/georgeto/gothic3sdk) © Georgeto, GPL-3.0. Third-party libraries inside the DLL: `THIRD-PARTY-NOTICES.txt`.
- Gothic 3 © Piranha Bytes / THQ Nordic. This is an unofficial fan modification.
