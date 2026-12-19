# ResistanceHUD — the enemy's resistances under its health bar (Gothic 3 + NewBalance)

**Version {{VERSION}}** · author: {{AUTHOR}} · developed with the help of Claude Opus 5.5 (Anthropic) · license GPL-3.0-or-later

*Русская версия: README_RU.md.*

**NewBalance** (Union+ TotalRebalance) gives monsters and NPCs damage resistances and weaknesses (golems: blunt ×1.5, blades immune; fire creatures: fire immune, …), but the game never shows them. ResistanceHUD writes them in one short line under the health bar of the focused target:

```
Fire ×1.5   Ice: immune   Blunt ×0.5
```

Green = the target takes more damage, orange = less, red = immune. A target without specials shows "Standard resistances" (or nothing, see `ShowNormal`).

The numbers are **not a copy**: the mod calls the same NewBalance function its damage formula uses, so the line always shows what is really applied — including enemies added by other mods.

## Requirements

- Gothic 3 with **Community Patch 1.75** (tested on CP 1.75.14).
- **Script_NewBalance.dll** (New Balance and Combat / TotalRebalance from Union+ 1.8.2). The function is found by a byte signature; with another NewBalance build the mod shows nothing and says so in `ResistanceHUD.log`.
- Optional: **Script_ScriptsMenu.dll** (settings page in the F10 menu), Union+ (UnionStarter).

## Installation

### Option A. Union+ (UnionStarter)

1. Copy everything inside the archive's `Union+` folder into your UnionStarter folder (e.g. `Gothic 3\Union+ v1.8.2\`) and let Windows merge the folders. `Mods\Script_ResistanceHUD` is the mod; `Scripts\ResistanceHUD.ini` is optional and adds the mod's settings tab on UnionStarter's Scripts page.
2. Start UnionStarter, tick **ResistanceHUD** (category Interface; it requires New Balance and Combat) and install the mods as usual.

### Option B. Manual

Copy the contents of the `Manual` folder into the game folder (where `Gothic3.exe` is):

```
Gothic 3\scripts\Script_ResistanceHUD.dll
Gothic 3\Ini\ResistanceHUD.ini
```

### Removal

Union+: untick the mod and reinstall. Manual: delete `scripts\Script_ResistanceHUD.dll` (and `Ini\ResistanceHUD.ini`, `ResistanceHUD.log`). The mod only draws; nothing is written to savegames.

## Settings

File `Gothic 3\Ini\ResistanceHUD.ini` (with Union+ also on the Scripts page, in game on the F10 page **ResistanceHUD**, where changes work at once):

| Setting | Default | Meaning |
|---------|---------|---------|
| `Enabled` | `true` | show the line |
| `ShowMode` | `always` | `always`, `hold` (only while `ShowKey` is held) or `toggle` (`ShowKey` switches it) |
| `ShowKey` | `LEFT ALT` | engine key name: `A`..`Z`, `F1`..`F15`, `LEFT ALT`, `NUM 0`, … |
| `ShowNormal` | `false` | also list ×1 damage types |
| `Language` | `en` | `en` or `ru` |
| `FontName`, `FontSize`, `FontBold` | `Arial`, `16`, `true` | font of the line |
| `OffsetY` | `4` | pixels below the health bar |

Damage types shown: Blunt, Edge, Missile, Fire, Ice, Lightning.

## Compatibility

- **Tested personally by the author in December 2026 on the Zliden Mod Pack** (Union+ 1.8.2).
- **No warranty:** the author has checked the mod only in the author's own game. Bugs are possible, and it has not been tested on other people's setups. Installation through Union+ 1.8.2 (UnionStarter) was checked by the author on 19 December 2026 on the Zliden Mod Pack. Make a save before installing.
- **No support:** the author made this mod for personal use and will not maintain or update it. If it is useful to you, use it however you like.
- Tested with a large Union+ 1.8.2 setup (TotalRebalance, Community Patch, about 40 script mods, ItemMap, StatBarValues, FloatingDamage).
- Drawing hooks the exported `CFFGFCWnd::OnPaint` like StatBarValues and ItemMap do. Every call is guarded: an error never reaches ItemMap's own guard (which would switch the U map off). After 3 errors the mod switches itself off until the next start and logs it.
- Peaceful townsfolk without a NewBalance role have no special resistances, so they get no line.

## Troubleshooting

Open `Gothic 3\ResistanceHUD.log` (rewritten at each game start).

| Log line | Meaning |
|----------|---------|
| `lookup: found at Script_NewBalance.dll+0x...` | Mod is working |
| `lookup: Script_NewBalance.dll is not loaded` | NewBalance is not installed: nothing to show |
| `lookup: signature found N times` | Another NewBalance build: the mod stays passive |
| `focus: 'Name' role '...' -> levels ...` | What was read for the current target |
| `paint: too many exceptions` | The line is switched off until the game is restarted |

## Permissions

**You may use this mod however you like, without asking:** include it in mod packs and collections (Union+ included), upload it to other sites, translate it, change it, take parts of the code for your own mods, fork it. Credit is welcome but not required.

The only condition comes from the GPL licence of the Gothic 3 SDK, which is built into the DLL: if you publish a **changed DLL**, publish its source code as well (under GPL-3.0-or-later). Unchanged copies need nothing at all.

## License and credits

- Licensed under the **GNU GPL v3.0 or later** (`LICENSE`); source code in the `Source` folder.
- Developed by {{AUTHOR}} with the help of **Claude Opus 5.5** (Anthropic AI model): reverse engineering, code, tests and texts were produced in AI-assisted sessions and checked in the game by the author.
- [Gothic 3 SDK](https://github.com/georgeto/gothic3sdk) © Georgeto, GPL-3.0. Third-party libraries inside the DLL: `THIRD-PARTY-NOTICES.txt`.
- The authors of NewBalance / TotalRebalance and StatBarValues, the Community Patch Team, the authors of Union+ / UnionStarter.
- Gothic 3 © Piranha Bytes / THQ Nordic. This is an unofficial fan modification.
