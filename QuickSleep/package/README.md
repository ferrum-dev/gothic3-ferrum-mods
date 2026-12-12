# QuickSleep — one-click sleep for Gothic 3

**Version {{VERSION}}** · author: {{AUTHOR}} · developed with the help of Claude Opus 5.5 (Anthropic) · license GPL-3.0-or-later

*Русская версия: `README_RU.md`.*

One click on a bed and the hero sleeps until the next morning — no time menu any more.

| Without the mod | With the mod |
|-----------------|--------------|
| Click the bed → menu "Sleep until the next morning / noon / evening / midnight" → click an entry | Click the bed → sleep until 8:00 |

Need a different time? **Hold Shift** while clicking the bed to get the normal menu, exactly as without the mod.

## Features

- One-click sleep on every bed in the game (`G3_Object_Interact_Bed_01`…`_06`).
- Default "until the next morning"; noon, evening or midnight can be chosen instead.
- Key for the normal menu: Shift, Ctrl or Alt.
- Settings page in the in-game scripts menu (**F10**, if Script_ScriptsMenu is installed): changes work at once, no restart.
- The mod chooses the menu entry exactly the way a mouse click does. The game itself still decides whether sleeping is allowed (combat, someone else's bed, …) and advances the clock. Sleep scripts, savegames and balance are untouched.
- Works with any game language: the entry is found by its script command `Sleep player 8`, not by its text.
- Dialogs with NPCs are never touched.
- Safe to install and remove at any time, no new game needed; nothing is written to savegames.

## Requirements

- Gothic 3 with **Community Patch 1.75** (tested: CP 1.75.14, `Game.dll` 1.75.20108.14 of 2022-01-15).
- Union+ (UnionStarter) is optional but supported.
- The mod only uses named (exported) Game.dll functions, so it will most likely work with other `Game.dll` builds too. If a required function is missing, it disables itself and writes the reason to `QuickSleep.log`; the game then behaves as without the mod.

## Installation

### Option A — Union+ (UnionStarter)

1. Copy the folder `Union+\Script_QuickSleep` into the `Mods` folder of your UnionStarter (e.g. `Gothic 3\Union+ v1.8.2\Mods\`).
2. Optional: copy `Union+\Scripts\QuickSleep.ini` into UnionStarter's `Scripts` folder (`Gothic 3\Union+ v1.8.2\Scripts\`). UnionStarter then shows a "QuickSleep" settings tab on its Scripts page.
3. Start UnionStarter, tick **QuickSleep** (category Gameplay) and install the mods as usual.

UnionStarter copies `scripts\Script_QuickSleep.dll` and `Ini\QuickSleep.ini` into the game folder and removes them again when the mod is unticked.

### Option B — manual

Copy the contents of the `Manual` folder into the game folder (where `Gothic3.exe` is):

```
Gothic 3\scripts\Script_QuickSleep.dll
Gothic 3\Ini\QuickSleep.ini
```

### Uninstall

- Union+: untick the mod and reinstall the mods.
- Manual: delete `scripts\Script_QuickSleep.dll` (optionally `Ini\QuickSleep.ini` and `QuickSleep.log`).

## Settings

`Gothic 3\Ini\QuickSleep.ini` (with Union+ also editable on the Scripts page):

```ini
[Main]
Enabled=true       ; true = one-click sleep on, false = normal menu
SleepUntil=8       ; 8 = next morning, 12 = noon, 20 = evening, 0 = midnight
BypassKey=Shift    ; hold this key while clicking a bed for the normal menu: Shift, Ctrl, Alt
```

Without the file the defaults above are used. Changes in the file take effect after restarting the game.

### In-game menu (F10)

If the scripts menu `Script_ScriptsMenu.dll` is installed (a separate script mod; ItemMap, TimeMultiplier and EscEndDialog also have pages there), press **F10** in the game and open the page **QuickSleep**:

| Menu entry | Setting | Values |
|------------|---------|--------|
| `Enabled (one click on a bed sleeps)` | `Enabled` | tick = on |
| `Sleep until hour (8, 12, 20, 0)` | `SleepUntil` | type 8, 12, 20 or 0 |
| `Normal menu key (0 Shift 1 Ctrl 2 Alt)` | `BypassKey` | 0 = Shift, 1 = Ctrl, 2 = Alt (+/- buttons) |

- Changes work from the next click on a bed, without a restart.
- **Save** writes the three values to `Ini\QuickSleep.ini` (the comments in the file stay). Without Save the changes last until the game is closed.
- Another hour than 8/12/20/0 is replaced by 8, another key number by 0 (Shift); the log says so and the menu then shows the corrected value.
- The menu labels are in English: the menu's font has no Cyrillic letters.
- Without `Script_ScriptsMenu.dll` the mod works as before, only with the ini file.

## Compatibility

- **Tested personally by the author in December 2026 on the Zliden Mod Pack** (Union+ 1.8.2).
- **No warranty:** the author has checked the mod only in the author's own game. Bugs are possible, and it has not been tested on other people's setups. Installation through Union+ (UnionStarter) has not been tested either: the author installed the mod by hand. Make a save before installing.
- **No support:** the author made this mod for personal use and will not maintain or update it. If it is useful to you, use it however you like.
- Tested together with a large Union+ mod pack (Zliden Mod Pack / TotalRebalance, Community Patch and about 40 script mods, including DialogueSkipper, QuickLoot, TimeMultiplier, G3Fixes and EscEndDialog by the same author). No conflicts found.
- The mod hooks three `gCInfoManager_PS` functions: `StartInfoManager`, `ShowDialogManager`, `OnProcess`. If another mod hooks the same functions, the hooks chain. The mod checks this itself and logs it (`selfcheck:` lines in `QuickSleep.log`).
- Sleep-limiting mods (e.g. TRLimitedSleep) keep working: if the game refuses to let you sleep, QuickSleep does not bypass it.
- Mods that change the bed menu entries are supported as long as an entry of the bed object with `Sleep player <hour>` exists; otherwise the normal menu stays.

## Troubleshooting

See `Gothic 3\QuickSleep.log` (rewritten on every game start).

| Log line | Meaning |
|----------|---------|
| `install: ok` | mod loaded and active |
| `install: ... (Enabled=false ...: passive)` | disabled in `Ini\QuickSleep.ini` |
| `install: export ... not found` / `install: FAILED` | different Game.dll, the mod disabled itself |
| `bed menu: 'FILLERX293' found` → `executed ... -> 1` | the bed click worked |
| `bed menu: Shift held` | normal menu shown on purpose |
| `menu: page 'QuickSleep' registered in the scripts menu (F10)` | the F10 page is there |
| `menu: Script_ScriptsMenu.dll not installed ...` | no scripts menu: settings only in the ini (normal) |
| `menu: now Enabled=... SleepUntil=... BypassKey=...` | a change made in the F10 menu is in use |
| `menu: saved ... to Ini\QuickSleep.ini` / `menu: saving ... FAILED` | the Save button worked / could not write the file |
| `selfcheck: ... hooked again after us` | another mod hooks the same function; usually fine, test the bed in game |

No `QuickSleep.log` at all: the game did not load the DLL. Check that it is in `Gothic 3\scripts\` and that no antivirus removed it.

## Antivirus

The mod is a DLL that hooks game functions at run time, as every Gothic 3 SDK script mod does; some antivirus programs flag this. The full source code is included and you can build it yourself (see `DEVELOPMENT.md`). File checksums: `SHA256SUMS.txt`.

## Permissions

**You may use this mod however you like, without asking:** include it in mod packs and collections (Union+ included), upload it to other sites, translate it, change it, take parts of the code for your own mods, fork it. Credit is welcome but not required.

The only condition comes from the GPL licence of the Gothic 3 SDK, which is built into the DLL: if you publish a **changed DLL**, publish its source code as well (under GPL-3.0-or-later). Unchanged copies need nothing at all.

## License and credits

- Licensed under the **GNU GPL v3.0 or later** (`LICENSE`); source code in `Source`.
- Developed by {{AUTHOR}} with the help of **Claude Opus 5.5** (Anthropic AI model): reverse engineering, code, tests and texts were produced in AI-assisted sessions and checked in the game by the author.
- [Gothic 3 SDK](https://github.com/georgeto/gothic3sdk) © Georgeto, GPL-3.0. Third-party libraries linked into the DLL (AsmJit, AsmTK, diStorm, EASTL, EABase): `THIRD-PARTY-NOTICES.txt`.
- Community Patch Team; the authors of Union+ / UnionStarter.
- Gothic 3 © Piranha Bytes / THQ Nordic. This is an unofficial fan modification.
