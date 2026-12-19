# CompanionGuard — sturdier, stronger, immortal companions (Gothic 3)

**Version {{VERSION}}** · author: {{AUTHOR}} · developed with the help of Claude Opus 5.5 (Anthropic) · license GPL-3.0-or-later

*Русская версия: README_RU.md.*

With **NewBalance** (Union+ TotalRebalance) every NPC-vs-NPC hit is multiplied by 0.5 in both directions and NPC armor is ignored, so companions die quickly against strong monsters and barely hurt them. CompanionGuard fixes that for **your party only**:

- companions **take** less damage (default ×0.5) and **deal** more (default ×2), on top of NewBalance's own factor;
- companions **cannot die**: the game treats them like its own unkillable NPCs (one hit takes at most 30 HP and never the last ones), and any deadly damage that still gets through only **knocks them out**.

## Who is protected

Members of the player's party with PartyMemberType **Party** (Gorn, Diego, Milten, Lester, …), **Mob** (hired fighters) or **Slave** (followers, e.g. extra companions of some perk mods). Summoned and mind-controlled creatures are not touched. Companion vs companion damage stays unchanged. The party is read from the game at runtime, so companions added by other mods are protected too.

## Requirements

- Gothic 3 with **Community Patch 1.75** (tested on CP 1.75.14).
- **Script_NewBalance.dll** (NewBalance / TotalRebalance from Union+ 1.8.2) for the damage factors. Without it, or with another NewBalance build, the damage part stays off (logged) and only immortality works.
- Optional: **Script_ScriptsMenu.dll** (settings page in the F10 menu), Union+ (UnionStarter).

## Installation

### Option A. Union+ (UnionStarter)

1. Copy everything inside the archive's `Union+` folder into your UnionStarter folder (e.g. `Gothic 3\Union+ v1.8.2\`) and let Windows merge the folders. `Mods\Script_CompanionGuard` is the mod; `Scripts\CompanionGuard.ini` is optional and adds the mod's settings tab on UnionStarter's Scripts page.
2. Start UnionStarter, tick **CompanionGuard** (category Gameplay) and install the mods as usual.

### Option B. Manual

Copy the contents of the `Manual` folder into the game folder (where `Gothic3.exe` is):

```
Gothic 3\scripts\Script_CompanionGuard.dll
Gothic 3\Ini\CompanionGuard.ini
```

### Removal

Union+: untick the mod and reinstall. Manual: delete `scripts\Script_CompanionGuard.dll` (and `Ini\CompanionGuard.ini`, `CompanionGuard.log`). Nothing is written to savegames, so it can be installed and removed at any time.

## Settings

File `Gothic 3\Ini\CompanionGuard.ini` (with Union+ also on the Scripts page, in game on the F10 page **CompanionGuard**, where changes work at once):

```ini
[Main]
Enabled=true       ; companion bonuses on
Immortal=true      ; companions cannot die (knock-out instead)
DamageTaken=0.50   ; damage companions take, 0..2
DamageDealt=2.00   ; damage companions deal, 0..10
```

## Compatibility

- **Tested personally by the author in December 2026 on the Zliden Mod Pack** (Union+ 1.8.2).
- **No warranty:** the author has checked the mod only in the author's own game. Bugs are possible, and it has not been tested on other people's setups. Installation through Union+ 1.8.2 (UnionStarter) was checked by the author on 19 December 2026 on the Zliden Mod Pack. Make a save before installing.
- **No support:** the author made this mod for personal use and will not maintain or update it. If it is useful to you, use it however you like.
- Tested with a large Union+ 1.8.2 setup (TotalRebalance, Community Patch, about 40 script mods, G3Fixes, Statuses).
- The NewBalance spot is found by a byte pattern, not a fixed address; the script functions `CanBeKilled` / `IsDeadlyDamage` and `PSRoutine::SetTask` / `Entity::Kill` are hooked in the chain-friendly way other script mods use.
- Quest scripts that really need a companion to die call the same functions: such a companion is knocked out instead. Switch `Immortal` off for that moment if a quest gets stuck.

## Troubleshooting

Open `Gothic 3\CompanionGuard.log` (rewritten at each game start).

| Log line | Meaning |
|----------|---------|
| `damage: NewBalance+0x... patched` | Damage factors active |
| `damage: Script_NewBalance.dll is not loaded` / `pattern found N times` | No or another NewBalance: damage factors off, immortality still works |
| `immortal: ... hooked` | Immortality active |
| `party: member X, type N ... -> protected` | X is protected |
| `guard: X - ... (HP n)` | A deadly hit on X was turned into a knock-out |
| `guard: NOT PROTECTED X died` | A party member of an unprotected type died (the line shows its type) |

## Permissions

**You may use this mod however you like, without asking:** include it in mod packs and collections (Union+ included), upload it to other sites, translate it, change it, take parts of the code for your own mods, fork it. Credit is welcome but not required.

The only condition comes from the GPL licence of the Gothic 3 SDK, which is built into the DLL: if you publish a **changed DLL**, publish its source code as well (under GPL-3.0-or-later). Unchanged copies need nothing at all.

## License and credits

- Licensed under the **GNU GPL v3.0 or later** (`LICENSE`); source code in the `Source` folder.
- Developed by {{AUTHOR}} with the help of **Claude Opus 5.5** (Anthropic AI model): reverse engineering, code, tests and texts were produced in AI-assisted sessions and checked in the game by the author.
- [Gothic 3 SDK](https://github.com/georgeto/gothic3sdk) © Georgeto, GPL-3.0. Third-party libraries inside the DLL: `THIRD-PARTY-NOTICES.txt`.
- The authors of NewBalance / TotalRebalance, the Community Patch Team, the authors of Union+ / UnionStarter.
- Gothic 3 © Piranha Bytes / THQ Nordic. This is an unofficial fan modification.
