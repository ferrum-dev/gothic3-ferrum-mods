# EscEndDialog — ESC ends the dialogue in Gothic 3

**Version {{VERSION}}** · author: {{AUTHOR}} · developed with the help of Claude Opus 5.5 (Anthropic) · license GPL-3.0-or-later

*Русская версия: `README_RU.md`.*

In a dialogue's choice menu, ESC now **selects "End"** and closes the conversation, exactly as a mouse click on "End" would.

| Without the mod | With the mod |
|-----------------|--------------|
| ESC only moves the highlight to "End". Enter does nothing either, so you have to click it with the mouse | ESC → the conversation ends |
| In a submenu (trade, teaching, …) ESC highlights "Back" | ESC → back to the main choice menu, a second ESC ends the conversation |

## Features

- Uses the game's own logic. The game already finds the exit entry on ESC (it highlights the first "End", "Back" or "Back one level" entry). The mod then runs that entry through the same code a mouse click uses. Dialogue scripts, quests, savegames and balance are untouched.
- Works with any game language: the entry is recognised by its type, not by its text.
- Story dialogues without an "End" entry: nothing happens, as before.
- Outside dialogues, and in the trade or inventory window, ESC behaves as before.
- Optional: ESC in a submenu can be set to only highlight "Back" (setting `EscInSubmenu`).
- Optional (since 1.2.0): another key or mouse button instead of ESC (setting `ExitHotkey`, e.g. `SPACE`, `BACKSPACE`, `MOUSE MIDDLE`): it ends the dialogue and closes the trade window like ESC, and ESC itself then behaves as without the mod.
- Safe to install and remove at any time, no new game needed; nothing is written to savegames.

## Requirements

- Gothic 3 with **Community Patch 1.75.14**: tested with `Game.dll` version 1.75.20108.14 of 2022-01-15 (also part of Union+ 1.8.x installs based on CP 1.75.14).
- **Other `Game.dll` builds (since 1.1.0):** the mod has no fixed addresses. At start it *finds* the internal (unexported) code it needs by class names (RTTI), exact code patterns, the `GFC.dll` functions that code calls and the exported `ExecuteDialogInfo`. So it keeps working when an update only moves this code around. If the dialogue code itself was rewritten, or anything is found twice, the mod **switches itself off** and writes the reason to `EscEndDialog.log`; the game then behaves as without the mod. It does not crash and does not patch blindly. If you use it with another `Game.dll`, please report whether ESC works (the log line `locate: layout differs from CP 1.75.14` tells you that you are on such a build).
- Union+ (UnionStarter) is optional but supported.

## Installation

### Option A — Union+ (UnionStarter)

1. Copy the folder `Union+\Script_EscEndDialog` into the `Mods` folder of your UnionStarter (e.g. `Gothic 3\Union+ v1.8.2\Mods\`).
2. Optional: copy `Union+\Scripts\EscEndDialog.ini` into UnionStarter's `Scripts` folder (`Gothic 3\Union+ v1.8.2\Scripts\`). UnionStarter then shows an "EscEndDialog" settings tab on its Scripts page.
3. Start UnionStarter, tick **EscEndDialog** (category Interface) and install the mods as usual.

UnionStarter copies `scripts\Script_EscEndDialog.dll` and `Ini\EscEndDialog.ini` into the game folder and removes them again when the mod is unticked.

If you installed an earlier version of this mod by hand (only `scripts\Script_EscEndDialog.dll`, no ini), delete that DLL first so Union+ owns the file.

### Option B — manual

Copy the contents of the `Manual` folder into the game folder (where `Gothic3.exe` is):

```
Gothic 3\scripts\Script_EscEndDialog.dll
Gothic 3\Ini\EscEndDialog.ini
```

### Uninstall

- Union+: untick the mod and reinstall the mods.
- Manual: delete `scripts\Script_EscEndDialog.dll` (optionally `Ini\EscEndDialog.ini` and `EscEndDialog.log`).

## Settings

`Gothic 3\Ini\EscEndDialog.ini` (with Union+ also editable on the Scripts page):

```ini
[Main]
Enabled=true       ; false = the mod patches nothing, ESC only highlights "End" as in the original game
EscInSubmenu=true  ; false = in a submenu ESC only highlights "Back"; in the main menu ESC still ends the dialogue
ExitHotkey=ESC     ; exit key instead of ESC (dialogue + trade); ESC = ESC as before
SelfCheck=true     ; false = skip the conflict check at the first ESC
```

Values `true/false` (also `1/0`, `yes/no`, `on/off`). Without the file or with an invalid value the defaults above are used. Changes take effect after restarting the game.

**In-game menu (since 1.3.0).** With the Union+ mod Script_ScriptsMenu installed, press **F10** in the game: the page **EscEndDialog** has "ESC in a submenu selects Back", "Use another exit key instead of ESC" and "Exit key" (click it, then press the new key). Changes apply at once; **Save** writes them to `Ini\EscEndDialog.ini`. A mouse button can only be set in the ini or in UnionStarter; `Enabled` and `SelfCheck` need a restart and are therefore only in the ini.

`ExitHotkey` uses the engine key names known from other mods (ItemMap, QuickLoot, DialogueSkipper...): `A`..`Z`, `0`..`9`, `F1`..`F15`, `SPACE`, `BACKSPACE`, `RETURN`, `TAB`, `CURSOR LEFT`, `NUM 0`..`NUM 9`, `LEFT SHIFT`, … (the full list is in the Union+ settings tab), plus `MOUSE MIDDLE` and `MOUSE 4`. The key acts when it is **released** in a dialogue or in the trade window, like ESC. With another key chosen, the real ESC only highlights "End" again, as in the original game. `MOUSE LEFT` and `MOUSE RIGHT` are refused (the left click selects entries, the right one skips lines with DialogueSkipper). Pick a key no other mod uses: the game and other mods still see the key, too. An unknown name is reported in the log and only ESC works.

## Compatibility

- **Tested personally by the author in December 2026 on the Zliden Mod Pack** (Union+ 1.8.2).
- **No warranty:** the author has checked the mod only in the author's own game. Bugs are possible, and it has not been tested on other people's setups. Installation through Union+ (UnionStarter) has not been tested either: the author installed the mod by hand. Make a save before installing.
- **No support:** the author made this mod for personal use and will not maintain or update it. If it is useful to you, use it however you like.
- Tested with a large Union+ mod pack (Community Patch 1.75.14 and about 40 script mods, including DialogueSkipper, QuickLoot, StatBarValues, TimeMultiplier, G3Fixes and QuickSleep by the same author). No conflicts.
- DialogueSkipper (skipping lines, instant dialogue menu) keeps working.
- The mod changes **one pointer** in memory: slot `+0x10C` of the `gCHUDViewDialog2` virtual table (the ESC handler of the dialogue menu). A conflict is only possible with another mod that changes the same slot or the code it points to. The mod checks this itself (see `selfcheck` below).
- Mods that add or change dialogue entries are fine: the mod does not look at entries' texts or scripts, only at the entry the game itself highlights on ESC.
- Scripts menu (`Script_ScriptsMenu.dll`, F10): the page "EscEndDialog" appears only if the menu is installed; without it the mod works from the ini alone. Do not choose the menu's own key (`ScriptsMenuHotkey` in `Ini\ScriptsMenu.ini`, F10 by default) or a key another mod uses as `ExitHotkey`: one press would then do both things.

## Troubleshooting: EscEndDialog.log

`Gothic 3\EscEndDialog.log` is rewritten on every game start.

| Log line | Meaning |
|----------|---------|
| `Script_EscEndDialog 1.3.0` | the DLL was loaded (version) |
| `settings: Enabled=1 EscInSubmenu=1 SelfCheck=1 ExitHotkey=ESC` | settings in effect (1 = true) |
| `settings: ...EscEndDialog.ini not found, using defaults` | no ini; defaults are used, this is fine |
| `install: ok (Game.dll at ...)` | mod active |
| `install: Enabled=false ...` | switched off in the ini |
| `hotkey: ExitHotkey=SPACE (engine key 57) - in dialogues it works like ESC` | the extra key is active |
| `hotkey: ExitHotkey=... is not a key name the engine knows` / `is not allowed` | invalid value: only ESC works |
| `hotkey: SPACE released in the dialogue - passing ESC to the game` | the extra key was used |
| `menu: page 'EscEndDialog' registered in the scripts menu (F10)` | the page is in the F10 menu |
| `menu: exit key set to ...` / `menu: saved ...` | changed / saved in the F10 menu |
| `locate: ...` (three lines) | where the code was found; `same layout as Game.dll CP 1.75.14` = the tested build, `layout differs` = another build, addresses found by search |
| `install: ... found 0 times` / `found 2 times` / `... not found ... - mod disabled` | this `Game.dll` has different dialogue code (or another mod already replaced the ESC handler): the mod switched itself off |
| `install: GFC.dll exports not found` | unexpected `GFC.dll`: mod off |
| `ESC: executing row 2 'BPANKRATZ30' (condType=51)` | ESC ran "End" (51) |
| `ESC: executing row 0 '...' (condType=52)` / `53` | ESC ran "Back" / "Back one level" |
| `ESC: row N is a submenu Back entry ..., EscInSubmenu=false - only highlighted` | as configured |
| `ESC: selected row N is not an exit entry ...` | the game highlighted something that is not an exit entry: nothing done |
| `selfcheck: ... own patch` | this mod's own pointer, normal |
| `selfcheck: ... modified by another mod` | another mod patched a *different* place in Game.dll, normal (a large mod pack shows hundreds of these) |
| `selfcheck: ! ... CONFLICT ...` | another mod changed code this mod relies on: test ESC in game; report it with the log |
| `selfcheck: RESULT OK` / `RESULT CHECK` | summary of the check |

No `EscEndDialog.log` at all: the game did not load the DLL. Check that it is in `Gothic 3\scripts\` and that no antivirus removed it.

## Antivirus

The mod is a DLL that changes a pointer in the game's memory at run time (`VirtualProtect`), as many Gothic 3 SDK script mods do; some antivirus programs flag this pattern. The full source code is included and you can build it yourself (see `DEVELOPMENT.md`). File checksums: `SHA256SUMS.txt`.

## Permissions

**You may use this mod however you like, without asking:** include it in mod packs and collections (Union+ included), upload it to other sites, translate it, change it, take parts of the code for your own mods, fork it. Credit is welcome but not required.

The only condition comes from the GPL licence of the Gothic 3 SDK, which is built into the DLL: if you publish a **changed DLL**, publish its source code as well (under GPL-3.0-or-later). Unchanged copies need nothing at all.

## License and credits

- Licensed under the **GNU GPL v3.0 or later** (`LICENSE`); source code in `Source`.
- Developed by {{AUTHOR}} with the help of **Claude Opus 5.5** (Anthropic AI model): reverse engineering, code, tests and texts were produced in AI-assisted sessions and checked in the game by the author.
- [Gothic 3 SDK](https://github.com/georgeto/gothic3sdk) © Georgeto, GPL-3.0. Third-party libraries linked into the DLL (AsmJit, AsmTK, diStorm, EASTL, EABase): `THIRD-PARTY-NOTICES.txt`.
- Community Patch Team; the authors of Union+ / UnionStarter.
- Gothic 3 © Piranha Bytes / THQ Nordic. This is an unofficial fan modification.
