# AutoSteal: how the mod was made and how to build it

## 1. How QuickLoot steals (research)

`Script_QuickLoot.dll` exports nothing useful, so its code was disassembled (pefile + capstone).

- **Manual steal** (quick loot key on an NPC): if the NPC is an NPC, not dead, not down and its routine task is `ZS_Sleep` or `ZS_MagicSleep` (case-insensitive), and QuickLoot's `QuickLootSteal` setting is on, the hero is not in combat (QuickLoot's own flag), has `Perk_MasterThief` (`PSInventory::IsSkillActive`) and sneaks (`AniState == Sneak`), QuickLoot calls
  `if (!Inventory.IsGeneratedPlunder()) Inventory.GeneratePlunderInvFromTreasureSets(); Inventory.TransferAllTo(hero);`
- **Autoloot** (hotkey O) is an unnamed function that takes items and corpses within 7.5 m in free line of sight (`IsFreeLOS(..., true)`). QuickLoot's per-frame tick calls it only when autoloot is on and its other conditions hold (no pause/menu/console/scripts menu, hero not frozen/down/dead/jumping/swimming, not `PS_Interact`, AllowWhenTransformed, AllowWithItemInHands, AllowInCombat). It never robs sleepers.
- `TransferAllTo` (Script.dll) skips merchandise stacks and the categories None, Spellbook and Skill; everything else moves in full, worn items are unequipped first.

## 2. How the mod works

On the first `gCSession::Process` frame (script DLLs load in no fixed order) the mod searches QuickLoot's code sections:

| What | Byte pattern |
|------|--------------|
| autoloot toggle (only for the log) | `80 3D <flag> 00  C6 05 <x> 01  0F 94 05 <flag>` |
| QuickLootSteal + in-combat flags | `80 3D <steal> 00  74 xx  68 <"Perk_MasterThief">` … `83 F8 03  75 xx  80 3D <combat> 00` |
| autoloot function | `55 8B EC 81 EC <frame>  80 3D <combat> 00  53 56 57` |

Each pattern must match exactly once, otherwise the mod does nothing. The autoloot function is hooked (`mCFunctionHook`, thiscall: the focus entity in ecx). After the original runs, at most every 200 ms, the mod applies QuickLoot's manual steal above to every sleeping NPC within 7.5 m in line of sight. The `state:` log line records QuickLootSteal / combat / sneak / perk whenever one of them changes.

### KeepTimeMultiplier

`Script_TimeMultiplier.dll` keeps "speed-up on" in one byte (hotkey F toggles it). Its per-frame update clears that byte for good when `IsMenuOpen`, `IsAnyPageOpen` or `gCInfoManager_PS::m_bIsRunning` (+0x14) is true. The info manager also runs short NPC comments and quest triggers (in the test: `TR_PlayerLootHammerSmith` fired by robbing a smith), so the speed-up went off after robbing although no dialogue was visible.

The mod finds the update by `A0 <on> 84 C0 74 xx 32 C0 A2 <on>` (the "if on, switch off" code) and the nearest `55 8B EC 83 E4 F8` before it, and hooks it. A change 1 → 0 *inside* the update is TimeMultiplier's own switch-off (F toggles in another function). The mod then logs the reason and, if an info was running or this mod robbed someone within the last 3 s and no menu is open, sets the byte back to 1 once no info and no page is open. Menu / page-only switch-offs and the F key are left alone.

### Scripts menu page (F10)

As in the author's other mods: `ScriptsMenuApi.h`, `RegisterScriptMenu`. Two bools (`Enabled`, `KeepTimeMultiplier`), taken over every frame; Save writes the two `[Main]` keys with `WritePrivateProfileString` (comments stay).

## 3. Building from source

Needed: Windows, Visual Studio 2022 Build Tools (workload "Desktop development with C++", MSVC v143, Windows SDK), CMake 3.16+ (part of Build Tools), git.

```powershell
git clone https://github.com/georgeto/gothic3sdk
cd gothic3sdk
git checkout 90bfd344de4510dda7ac9da7461cc7f1eac911f7
cd ..
```

Put the `Source` folder next to it (`<folder>\AutoSteal\mod`, `<folder>\AutoSteal\tests`) and pass the SDK path (`G3SDK_DIR`, default `../../EscEndDialog/gothic3sdk`):

```powershell
cmake -S AutoSteal\mod -B AutoSteal\mod\build -A Win32 -DG3SDK_DIR="C:/path/gothic3sdk"
cmake --build AutoSteal\mod\build --config Release
```

Output: `mod\build\Release\Script_AutoSteal.dll`. On first configure CMake downloads the SDK dependencies from GitHub. The build must be 32-bit (`-A Win32`).

## 4. Tests

- `tests\Test-AutoSteal.ps1`: static test, read-only. Runs the same byte searches on the installed QuickLoot and TimeMultiplier, checks the Script.dll / Game.dll exports the mod imports, the installation and the ini.
  ```powershell
  powershell -ExecutionPolicy Bypass -File tests\Test-AutoSteal.ps1 -GameDir "C:\Games\Gothic 3"
  ```
- `tests\README.md`: in-game checklist.

## 5. Source layout

| File | Purpose |
|------|---------|
| `mod\Script_AutoSteal.cpp` | the mod: QuickLoot/TimeMultiplier search, hooks, robbing, settings, F10 page, debug, log |
| `mod\ScriptsMenuApi.h` | interface of Script_ScriptsMenu.dll |
| `mod\Version.h`, `mod\Script_AutoSteal.rc` | version and VERSIONINFO resource |
| `mod\CMakeLists.txt` | build |
| `tests\` | static test, checklist |
| `package\` | texts and `build-release.ps1` |
