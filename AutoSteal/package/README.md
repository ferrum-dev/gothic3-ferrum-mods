# AutoSteal — QuickLoot's autoloot also robs sleeping NPCs (Gothic 3)

**Version {{VERSION}}** · author: {{AUTHOR}} · developed with the help of Claude Opus 5.5 (Anthropic) · license GPL-3.0-or-later

The script mod QuickLoot has two ways to take things: the quick loot key, which also robs a **sleeping** NPC when you sneak up with the Master Thief perk, and **autoloot** (hotkey **O**), which picks up items and corpses around you on its own but never robs sleepers.

AutoSteal closes that gap: **while autoloot is on, sneaking past a sleeping NPC robs them automatically**, exactly as if you had used QuickLoot's steal on them.

## Features

- Same rules as QuickLoot's manual steal: the NPC sleeps (`ZS_Sleep` / `ZS_MagicSleep`), QuickLoot's `QuickLootSteal` is on, the hero has **Perk_MasterThief**, **sneaks** and is not in combat.
- Same range as autoloot: 7.5 m with free line of sight. Runs only when QuickLoot's autoloot itself runs (hotkey O on, no menu, not jumping/swimming, QuickLoot's AllowInCombat / AllowWithItemInHands / AllowWhenTransformed).
- Same items: QuickLoot's two calls, `GeneratePlunderInvFromTreasureSets` (if the NPC's loot was not generated yet) and `TransferAllTo(hero)`. Worn and held items are taken too; merchandise, spells and skills stay (the game's own rule).
- **KeepTimeMultiplier** (optional): TimeMultiplier (hotkey F) switches its speed-up off for good whenever a dialogue or a short NPC comment starts, and some quest scripts fire such a comment when you pick up an item. AutoSteal switches the speed-up back on after the dialogue/comment, or after robbing. Menus and pages (inventory, map, trading…) still switch it off as before, and the F key works as usual.
- Settings page in the in-game scripts menu (**F10**, if Script_ScriptsMenu is installed); changes work at once.
- Safe to install and remove at any time, no new game needed, nothing is written to saves.

## Requirements

- Gothic 3 with **Community Patch 1.75** (tested on CP 1.75.14).
- **Script_QuickLoot.dll** (QuickLoot 1.0.1, as shipped with Union+ 1.8.2). AutoSteal finds QuickLoot's autoloot code by its bytes; with an unknown QuickLoot build it does nothing and says so in `AutoSteal.log`.
- Optional: **Script_TimeMultiplier.dll** (for KeepTimeMultiplier), **Script_ScriptsMenu.dll** (for the F10 page), Union+ (UnionStarter).

## Installation

### Option A. Union+ (UnionStarter)

1. Copy everything inside the archive's `Union+` folder into your UnionStarter folder (e.g. `Gothic 3\Union+ v1.8.2\`) and let Windows merge the folders. `Mods\Script_AutoSteal` is the mod; `Scripts\AutoSteal.ini` is optional and adds the mod's settings tab on UnionStarter's Scripts page.
2. Start UnionStarter, tick **AutoSteal** (category Gameplay; QuickLoot must be ticked too) and install the mods as usual.

### Option B. Manual

Copy the contents of the `Manual` folder into the game folder (where `Gothic3.exe` is):

```
Gothic 3\scripts\Script_AutoSteal.dll
Gothic 3\Ini\AutoSteal.ini
```

### Removal

- Union+: untick the mod and reinstall the mods.
- Manual: delete `scripts\Script_AutoSteal.dll` (and, if you like, `Ini\AutoSteal.ini` and `AutoSteal.log`).

## Usage

1. Learn **Master Thief** (Perk_MasterThief) and make sure QuickLoot's `QuickLootSteal` is on.
2. Switch autoloot on with **O** (QuickLoot starts with it off after every game start).
3. Sneak (crouch) near sleeping NPCs. Everything they carry moves to your inventory.

## Settings

File `Gothic 3\Ini\AutoSteal.ini` (with Union+ also on the Scripts page):

```ini
[Main]
Enabled=true             ; autoloot robs sleeping NPCs
KeepTimeMultiplier=true  ; switch TimeMultiplier's speed-up back on after dialogues and robbing
Debug=false              ; test only: extra log, F11 teleports to the nearest sleeper
```

Changes in the file apply after restarting the game.

### In-game menu (F10)

| Menu item | Setting |
|-----------|---------|
| `Enabled (autoloot robs sleeping NPCs)` | `Enabled` |
| `Keep TimeMultiplier on after dialogues` | `KeepTimeMultiplier` |

Changes work at once; **Save** writes them to `Ini\AutoSteal.ini` (comments in the file stay).

## Compatibility

- **Tested personally by the author in December 2026 on the Zliden Mod Pack** (Union+ 1.8.2).
- **No warranty:** the author has checked the mod only in the author's own game. Bugs are possible, and it has not been tested on other people's setups. Installation through Union+ 1.8.2 (UnionStarter) was checked by the author on 19 December 2026 on the Zliden Mod Pack. Make a save before installing.
- **No support:** the author made this mod for personal use and will not maintain or update it. If it is useful to you, use it however you like.
- Tested with a large Union+ mod setup (Zliden Mod Pack / TotalRebalance, Community Patch, about 40 script mods, including QuickLoot, TimeMultiplier, G3Fixes, and EscEndDialog, QuickSleep, DialogHotkeys by the same author).
- AutoSteal hooks two functions inside other mods: QuickLoot's autoloot function and TimeMultiplier's update function. Both are found by their code; if they are not found, that part simply stays off.
- Robbing a sleeper counts like QuickLoot's steal: quest scripts that react to taking an item react the same way.

## Troubleshooting

Open `Gothic 3\AutoSteal.log` (rewritten at each game start).

| Log line | Meaning |
|----------|---------|
| `install: QuickLoot autoloot hooked - ready` | Mod is working |
| `quickloot: ... not loaded` / `unknown Script_QuickLoot.dll version` | No QuickLoot or a different build: the mod does nothing |
| `state: autoloot running; QuickLootSteal on, in combat no, sneaking NO, ...` | Why nobody is robbed right now (here: not sneaking) |
| `robbed Name at 5.9 m: 3 of 7 stack(s) taken, 4 left` | A sleeper was robbed (what is left is merchandise, spells or skills) |
| `install: TimeMultiplier update hooked` | KeepTimeMultiplier is active |
| `timemultiplier: switched itself off - menu ..., page ..., info ...` | What switched the speed-up off, and whether AutoSteal switches it back on |

If nobody is robbed: autoloot off (press O), not sneaking, no Master Thief perk, QuickLootSteal off, or in combat — the `state:` line says which.

## Antivirus

The mod is a DLL that hooks game functions at start (all SDK-based Gothic 3 script mods work this way); some antivirus programs find that suspicious. The full source code is included and you can build the mod yourself (see `DEVELOPMENT.md`). Checksums are in `SHA256SUMS.txt`.

## Permissions

**You may use this mod however you like, without asking:** include it in mod packs and collections (Union+ included), upload it to other sites, translate it, change it, take parts of the code for your own mods, fork it. Credit is welcome but not required.

The only condition comes from the GPL licence of the Gothic 3 SDK, which is built into the DLL: if you publish a **changed DLL**, publish its source code as well (under GPL-3.0-or-later). Unchanged copies need nothing at all.

## License and credits

- Licensed under the **GNU GPL v3.0 or later** (`LICENSE`); source code in the `Source` folder.
- Developed by {{AUTHOR}} with the help of **Claude Opus 5.5** (Anthropic AI model): reverse engineering, code, tests and texts were produced in AI-assisted sessions and checked in the game by the author.
- [Gothic 3 SDK](https://github.com/georgeto/gothic3sdk) © Georgeto, GPL-3.0. Third-party libraries inside the DLL: see `THIRD-PARTY-NOTICES.txt`.
- The authors of QuickLoot and TimeMultiplier, the Community Patch Team, the authors of Union+ / UnionStarter.
- Gothic 3 © Piranha Bytes / THQ Nordic. This is an unofficial fan modification.
