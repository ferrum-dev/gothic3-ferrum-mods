# QuestMarkers — quest map: who to turn quests in to, where the targets are (Gothic 3)

**Version {{VERSION}}** · author: {{AUTHOR}} · developed with the help of Claude Opus 5.5 (Anthropic) · license GPL-3.0-or-later

*Русская версия: README_RU.md.*

> **Limits.** The markers are worked out from the quest and dialogue data of the game. For unusual quests, especially from other mods, a target or an NPC may sometimes be shown inaccurately or not at all.

> **Interface language: Russian only** (map legend, list and world markers). The quest, NPC and item names come from the game, in the game's language.

Gothic 3 has hundreds of quests and no quest markers. It is easy to finish a task and forget to turn it in — and lose the XP. QuestMarkers adds a **quest map** (key **J**) and **markers in the world**:

- **green** — finished quests you can turn in **right now**, at the NPC who accepts them;
- **orange** — solved quests whose NPC has something more to say (reward, next step);
- **yellow** — running quests: who to report to later, next steps of the quest;
- **violet target** — targets of running quests: whom to find, kill, beat, escort, where to go, which items to pick up (with an icon per task type);
- **blue "!"** — quests that can be taken now;
- **grey hourglass** — "later" steps ("потом"): the talk is not available yet, first collect items or do something else;
- **"Ищу предметы" (items I look for)** — items you list in a text file: where they lie in the world, who carries or sells them, which creatures drop them, which talk gives them.

Everything is read from the game at runtime (quest manager, dialog infos, the world), so **quests, NPCs and items added by other mods are shown too**. The mod only reads: nothing in the game or the savegame is changed.

## Using the map

| Action | Result |
|--------|--------|
| **J** / Esc | open / close the map (the game is paused, like ItemMap's U map) |
| Wheel, drag | zoom, pan (over the list: scroll) |
| Click a list line or a marker | show only that quest (focus); a second click shows the whole quest; **right click** clears the focus |
| Click a group of markers | zoom in; if the group has one quest (or the map is fully zoomed in), focus on it |
| Click a legend checkbox | switch that layer or target group on/off (saved to the ini) |
| Click a legend name | show only that layer or target group; click again or right click to show everything |
| **Space**, middle button, bottom-right button | centre on the player |
| Typing on the map | search by quest / NPC / place name |
| **✕** at the right of a list line | hide that quest everywhere; legend line "Скрытые квесты" shows them, **↺** brings one back |

The number at a marker is how many quests that NPC or group has. With the map closed, markers over NPCs and targets in the world show what to do and the distance (switch with `WorldMarkers`). A quest focused on the map stays visible at any distance, at the screen edge.

**Items you look for:** create `Gothic 3\Ini\QuestMarkers.find.txt`, one item template per line (e.g. `It_Recipe_Breastplate`), `#` starts a comment. The file is read every time the map opens.

## Requirements

- Gothic 3 with **Community Patch 1.75** (tested on CP 1.75.14).
- Optional: **ItemMap** — if installed, its detailed world map picture is used (a 2048×2048 copy is made once from your own ItemMap file; nothing of ItemMap is shipped). Without ItemMap the game's own map picture is used.
- Optional: Union+ (UnionStarter).

## Installation

### Option A. Union+ (UnionStarter)

1. Copy everything inside the archive's `Union+` folder into your UnionStarter folder (e.g. `Gothic 3\Union+ v1.8.2\`) and let Windows merge the folders. `Mods\Script_QuestMarkers` is the mod; `Scripts\QuestMarkers.ini` is optional and adds the mod's settings tab on UnionStarter's Scripts page.
2. Start UnionStarter, tick **QuestMarkers** (category Interface) and install the mods as usual.

### Option B. Manual

Copy the contents of the `Manual` folder into the game folder (where `Gothic3.exe` is):

```
Gothic 3\scripts\Script_QuestMarkers.dll
Gothic 3\Ini\QuestMarkers.ini
Gothic 3\Data\_compiledImage\QuestMarkers\QM_*.png   (icons)
```

Icons are found only after a game restart.

### Removal

Union+: untick the mod and reinstall. Manual: delete `scripts\Script_QuestMarkers.dll`, `Data\_compiledImage\QuestMarkers\`, `Ini\QuestMarkers*.*` and `QuestMarkers.log`. Nothing is written to savegames; hidden quests are stored in `Ini\QuestMarkers.hidden.txt`.

## Settings

`Gothic 3\Ini\QuestMarkers.ini` (comments in English and Russian inside). The most useful ones:

| Setting | Default | Meaning |
|---------|---------|---------|
| `Hotkey` | `J` | key of the map window (engine key name) |
| `ShowReady` / `ShowBlocked` / `ShowRunning` / `ShowTargets` / `ShowTake` | `true` / `true` / `false` / `true` / `false` | map layers (also clickable in the legend) |
| `HideTargets` | empty | hidden target groups: `kill, fight, drive, escort, place, talk, item, plunder, free, spell, other` |
| `WorldMarkers` | `true` | markers in the world |
| `WorldRadius` | `60` | radius of world markers, m |
| `WorldText` | `look` | text over NPCs: `look` (only the one you look at), `never`, `always` |
| `MapImage` | `auto` | `auto`, `itemmap` (full ItemMap picture, ~125 MB of memory), `game` |
| `HideHud` | `true` | hide the compass, bars and other mods' HUD texts while the map is open |

## Compatibility

- **Tested personally by the author in December 2026 on the Zliden Mod Pack** (Union+ 1.8.2: Community Patch, Quest Packet, Content Mod, Lively Towns Mod, Conquest, TotalRebalance, about 40 script mods incl. ItemMap). Quests and talks of these mods (e.g. the FILLER talks of the Community Patch) show on the map.
- **No warranty:** the author has checked the mod only in the author's own game. Bugs are possible, and it has not been tested on other people's setups. Installation through Union+ 1.8.2 (UnionStarter) was checked by the author on 19 December 2026 on the Zliden Mod Pack. Make a save before installing.
- **No support:** the author made this mod for personal use and will not maintain or update it. If it is useful to you, use it however you like.
- Drawing hooks the exported `CFFGFCWnd::OnPaint` like ItemMap does. Everything inside is guarded, so an error never reaches ItemMap's guard (which would switch the U map off); 3 errors in a row switch QuestMarkers off until the next start (logged).
- Memory: Gothic 3 is a 32-bit game. The default `MapImage=auto` uses a small copy of the map; the full ItemMap picture costs ~125 MB and is loaded only with `MinFreeMB` free.
- NPCs that are switched off by the story (e.g. town NPCs that Lively Towns Mod swaps in later) get no marker until they appear.

## Troubleshooting

Open `Gothic 3\QuestMarkers.log` (rewritten at each game start). It lists what was collected (`collect: ...`), why a talk got no marker (`unmarked:`, `target:`, `give:` lines) and any exceptions.

## Permissions

**You may use this mod however you like, without asking:** include it in mod packs and collections (Union+ included), upload it to other sites, translate it, change it, take parts of the code for your own mods, fork it. Credit is welcome but not required.

The only condition comes from the GPL licence of the Gothic 3 SDK, which is built into the DLL: if you publish a **changed DLL**, publish its source code as well (under GPL-3.0-or-later). Unchanged copies need nothing at all.

## License and credits

- Licensed under the **GNU GPL v3.0 or later** (`LICENSE`); source code in the `Source` folder. The icons are generated by `mod\make_icons.py` (part of the source).
- Developed by {{AUTHOR}} with the help of **Claude Opus 5.5** (Anthropic AI model): research of the quest data, code, tests and texts were produced in AI-assisted sessions and checked in the game by the author.
- [Gothic 3 SDK](https://github.com/georgeto/gothic3sdk) © Georgeto, GPL-3.0. Third-party libraries inside the DLL: `THIRD-PARTY-NOTICES.txt`.
- The authors of ItemMap (fyryNy, Qantax) for the idea of a map window, the Community Patch Team, the authors of Union+ / UnionStarter.
- Gothic 3 © Piranha Bytes / THQ Nordic. This is an unofficial fan modification.
