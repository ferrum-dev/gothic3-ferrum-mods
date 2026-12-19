# DialogHotkeys — choose dialogue replies with number keys in Gothic 3

**Version {{VERSION}}** · author: {{AUTHOR}} · developed with the help of Claude Opus 5.5 (Anthropic) · license GPL-3.0-or-later

Keys **1–9** choose a reply in a dialogue: **1** is the first line of the menu, **2** the second, and so on. No more moving the mouse to the right line.

| Without the mod | With the mod |
|-----------------|--------------|
| Move the mouse to the line → click | Press the number of the line |

Especially handy with high Thievery, when every NPC has "pickpocket" as the first line: now it is just key **1**.

## Features

- Keys **1–9** above the letters and **NUM 1–NUM 9** on the numpad. Each group can be switched on or off.
- The reply is executed exactly like a mouse click. The game itself checks conditions, gives experience, takes money and so on. Dialogues, scripts and balance are unchanged.
- **No accidental choices.** A reply is chosen when the key is **released**, and only if the key was pressed while that menu was already on screen. Holding "1" while the NPC talks, or when a new menu opens after a choice (for example a teacher's submenu with a paid lesson in the first line), does nothing: release the key and press it again.
- A number larger than the number of lines does nothing (e.g. "7" when there are three replies).
- Outside dialogues the mod leaves the number keys alone: quick slots, trading and menus work as usual.
- Settings page in the in-game scripts menu (**F10**, if Script_ScriptsMenu is installed); changes work at once.
- Works with any game language. Safe to install and remove at any time, no new game needed, nothing is written to saves.

## Requirements

- Gothic 3 with **Community Patch 1.75** (tested on CP 1.75.14, `Game.dll` 1.75.20108.14 of 15.01.2022).
- Union+ (UnionStarter) is optional but supported.
- The mod uses only named Game.dll functions (exports), so it will most likely work with other `Game.dll` builds too. If a function is missing, the mod switches itself off and writes the reason to `DialogHotkeys.log`; the game then behaves as without it.

## Installation

### Option A. Union+ (UnionStarter)

1. Copy everything inside the archive's `Union+` folder into your UnionStarter folder (e.g. `Gothic 3\Union+ v1.8.2\`) and let Windows merge the folders. `Mods\Script_DialogHotkeys` is the mod; `Scripts\DialogHotkeys.ini` is optional and adds the mod's settings tab on UnionStarter's Scripts page.
2. Start UnionStarter, tick **DialogHotkeys** (category Interface) and install the mods as usual.

### Option B. Manual

Copy the contents of the `Manual` folder into the game folder (where `Gothic3.exe` is):

```
Gothic 3\scripts\Script_DialogHotkeys.dll
Gothic 3\Ini\DialogHotkeys.ini
```

### Removal

- Union+: untick the mod and reinstall the mods.
- Manual: delete `scripts\Script_DialogHotkeys.dll` (and, if you like, `Ini\DialogHotkeys.ini` and `DialogHotkeys.log`).

## Settings

File `Gothic 3\Ini\DialogHotkeys.ini` (with Union+ also on the Scripts page):

```ini
[Main]
Enabled=true      ; true = keys choose replies, false = the mod does nothing
DigitKeys=true    ; keys 1-9 above the letters
NumpadKeys=true   ; keys NUM 1 - NUM 9
```

Without the file all three are `true`. Changes in the file apply after restarting the game.

### In-game menu (F10)

With the scripts menu `Script_ScriptsMenu.dll` installed, press **F10** in the game and open the page **DialogHotkeys**:

| Menu item | Setting |
|-----------|---------|
| `Enabled (keys choose dialogue replies)` | `Enabled` |
| `Keys 1-9` | `DigitKeys` |
| `Numpad keys NUM 1-9` | `NumpadKeys` |

Changes work at once; **Save** writes them to `Ini\DialogHotkeys.ini` (comments in the file stay).

## Compatibility

- **Tested personally by the author in December 2026 on the Zliden Mod Pack** (Union+ 1.8.2).
- **No warranty:** the author has checked the mod only in the author's own game. Bugs are possible, and it has not been tested on other people's setups. Installation through Union+ 1.8.2 (UnionStarter) was checked by the author on 19 December 2026 on the Zliden Mod Pack. Make a save before installing.
- **No support:** the author made this mod for personal use and will not maintain or update it. If it is useful to you, use it however you like.
- Tested with a large Union+ mod setup (Zliden Mod Pack / TotalRebalance, Community Patch, about 40 script mods, including DialogueSkipper, QuickLoot, TimeMultiplier, G3Fixes, and EscEndDialog and QuickSleep by the same author). No conflicts found.
- **EscEndDialog**: ESC still ends the conversation. If you set EscEndDialog's exit key to a digit (`ExitHotkey=1`…`9`), one press does both, so better choose another key there.
- **DialogueSkipper**: if its skip key is a digit, you can hold it while skipping lines. When the menu appears, nothing is chosen, because the key was pressed before the menu.
- The mod hooks five `gCInfoManager_PS` functions: `StartInfoManager`, `ShowDialogManager`, `ExecuteDialogInfo`, `OnEndInfoManager`, `OnProcess`. Hooks of other mods on the same functions chain; `DialogHotkeys.log` then says `install: note - ... is already hooked by another mod`.

## Troubleshooting

Open `Gothic 3\DialogHotkeys.log` (rewritten at each game start).

| Log line | Meaning |
|----------|---------|
| `install: ok` | Mod loaded |
| `install: FAILED` / `export ... not found` | Different Game.dll, the mod switched itself off |
| `poll: first dialogue frame` | First conversation after start: the mod reads the keys |
| `key 1: choosing entry 1 of 5 '...'` | The key worked (internal name of the reply in quotes) |
| `key 7: the menu has only 3 entries` | No line with that number, nothing done |
| `menu: now ...` / `menu: saved ...` | Change from F10 applied / saved |

If a key does nothing and there is no `key ...` line in the log:
- the key was pressed before the menu appeared: release it and press again;
- that key group is switched off in F10 or in the ini;
- the game menu or F10 is open.

No `DialogHotkeys.log` at all means the game did not load the DLL: check that it is in `Gothic 3\scripts\` and that no antivirus removed it.

## Antivirus

The mod is a DLL that hooks game functions at start (all SDK-based Gothic 3 script mods work this way); some antivirus programs find that suspicious. The full source code is included and you can build the mod yourself (see `DEVELOPMENT.md`). Checksums are in `SHA256SUMS.txt`.

## Permissions

**You may use this mod however you like, without asking:** include it in mod packs and collections (Union+ included), upload it to other sites, translate it, change it, take parts of the code for your own mods, fork it. Credit is welcome but not required.

The only condition comes from the GPL licence of the Gothic 3 SDK, which is built into the DLL: if you publish a **changed DLL**, publish its source code as well (under GPL-3.0-or-later). Unchanged copies need nothing at all.

## License and credits

- Licensed under the **GNU GPL v3.0 or later** (`LICENSE`); source code in the `Source` folder.
- Developed by {{AUTHOR}} with the help of **Claude Opus 5.5** (Anthropic AI model): reverse engineering, code, tests and texts were produced in AI-assisted sessions and checked in the game by the author.
- [Gothic 3 SDK](https://github.com/georgeto/gothic3sdk) © Georgeto, GPL-3.0. Third-party libraries inside the DLL (AsmJit, AsmTK, diStorm, EASTL, EABase): see `THIRD-PARTY-NOTICES.txt`.
- Community Patch Team, the authors of Union+ / UnionStarter.
- Gothic 3 © Piranha Bytes / THQ Nordic. This is an unofficial fan modification.
