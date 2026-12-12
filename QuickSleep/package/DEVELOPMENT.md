# QuickSleep — how it was developed and how to build it

*Русская версия: `DEVELOPMENT_RU.md`.*

## 1. How the game handles sleeping (research)

**Hypothesis from the game files.** `Game.dll` has no dedicated sleep window (no such class among its `gCHUDPage…` RTTI names), but `stringtable.ini` contains the entries `INFO_FILLERX2…` "Sleep until the next morning / noon / the next evening / midnight". So the sleep menu is an ordinary dialog whose entries are `gCInfo_PS` records.

**Diagnostic DLL** (`Source\diag\Script_QuickSleepDiag.cpp`), log only: every hook writes to a log and calls the original. Hooks: the `gCInfoManager_PS` exports (`StartInfoManager`, `ShowDialogManager`, `HideDialogManager`, `ExecuteDialogInfo`, `OnInfoScriptStarted/Finished`, `OnCommandCompleted`, `EndInfoManager`, `OnEndInfoManager`) and `gCScriptAdmin::CallScript/CallScriptFromScript`. On every menu it dumps all entries (name, owner, type, script lines) and the game clock.

**What the log showed** (one bed, four sleeps):

```
StartInfoManager self='PC_Hero' other='G3_Object_Interact_Bed_01'
ShowDialogManager (menu shown)
  [0] name='FILLERX293' owner='G3_Object_Interact_Bed_01' text='Sleep until the next morning'
        line 1: cmd='Sleep' e1='player' id1='8'
  [1] FILLERX294 noon      -> Sleep player 12
  [2] FILLERX295 evening   -> Sleep player 20
  [3] FILLERX296 midnight  -> Sleep player 0
  [4] BPANKRATZ30 'End' (owner PC_Hero, condType=51 End)
ExecuteDialogInfo  FILLERX293
OnEndInfoManager (dialog closed)   clock: day 31 08:56 -> day 32 08:00
```

Conclusions:
- The bed is the dialog partner (an object without NPC property set); the sleep entries belong to it.
- `Sleep` is a built-in info-script command: it advances the clock at once and the game closes the dialog by itself. Script_Game.dll scripts (`PlayerSleep`, …) are not involved.
- A mouse click on an entry ends in `gCInfoManager_PS::ExecuteDialogInfo(info)`. This was found while developing EscEndDialog: the `gCHUDListCtrlDialog` click path calls exactly this function.
- There are six bed objects `G3_Object_Interact_Bed_01…06`, each with its own four entries, all defined in the base `Data\Infos.pak`.

## 2. How the mod works

Three Game.dll exports are hooked (`mCFunctionHook` from the Gothic 3 SDK):

1. **`StartInfoManager`** — a new dialog session: reset state.
2. **`ShowDialogManager`** (after the original): if the partner is not an NPC and an entry owned by that partner has the script line `Sleep player <SleepUntil>`, remember it — unless the bypass key (Shift) is held.
3. **`OnProcess`** (next frame): if the dialog is still running, no script is busy and the entry is still offered → `ExecuteDialogInfo(entry)`.

Why the next frame: the menu is shown from inside `StartInfoManager`, the dialog is not fully open yet. Executing the entry right away (sleep → `EndInfoManager`) would close the dialog in the middle of opening it. A real mouse click also arrives later, from window message processing.

Safety:
- Only exports by name, no raw addresses. If an export is missing or a hook fails, the mod disables itself (`install: FAILED`); installed hooks then only call the original.
- At most one automatic choice per dialog session, so the mod cannot loop.
- Entry not found, unreadable (reading is wrapped in SEH) or gone from the menu → the normal menu stays.
- Self-check: at install it logs functions that another DLL had already hooked; at the first bed menu it logs functions hooked again after it (`selfcheck:`).

The SDK-free recognition logic lives in `QuickSleepLogic.h` and is covered by the unit test.

### Page in the scripts menu (F10), since 1.2.0

`Script_ScriptsMenu.dll` (an ImGui overlay, no documentation) is used through the interface reconstructed for EscEndDialog: `ScriptsMenuApi.h`, export `RegisterScriptMenu(SScriptMenu const *)`, `UnregisterScriptMenu(name)` on unload. The menu edits the values directly in the mod's memory; its Save button calls a function of the mod without arguments.

- Registration in `ScriptInit`, only after a successful install and only if `scripts\Script_ScriptsMenu.dll` exists. Script DLLs load alphabetically, so `GetScriptAdmin().LoadScriptDLL("Script_ScriptsMenu.dll")` is called first (as ItemMap and EscEndDialog do).
- The settings are only used when a dialog menu is shown, so the `ShowDialogManager` hook takes the menu values over right there (`SyncMenuSettings`). That is why every change works from the next bed click without a restart, and no per-frame component is needed.
- Types: `Enabled` bool; `SleepUntil` int field with step 0 (typed, no +/- that would pass invalid hours); `BypassKey` int 0/1/2 with step 1. There is no list type. Four bools for the hour were rejected: the menu cannot uncheck the others, the mod only sees the values at the next bed click. The key type was rejected because it captures `WM_KEYDOWN` and Alt only sends `WM_SYSKEYDOWN`.
- Invalid values: hour → 8, key number → 0 (Shift), logged, the menu field is corrected.
- Save: `WritePrivateProfileString` for the three keys of `[Main]`; it only replaces the `key=value` lines, the comments stay (checked by the unit test).
- Labels are ASCII: the DLL only contains the embedded ImGui font ProggyClean (no font file is loaded), which has no Cyrillic glyphs.
- SDK-free part: `QuickSleepMenu.h` (page, value checks, ini writing), covered by the unit test together with the structure sizes 0x1C/0x10.

## 3. Building from source

Requirements: Windows, Visual Studio 2022 Build Tools (workload "Desktop development with C++", MSVC v143, Windows SDK), CMake 3.16+ (shipped with the Build Tools), git.

```powershell
git clone https://github.com/georgeto/gothic3sdk
cd gothic3sdk
git checkout 90bfd344de4510dda7ac9da7461cc7f1eac911f7
cd ..
cmake -S QuickSleep\mod -B QuickSleep\mod\build -A Win32 -DG3SDK_DIR="C:/path/gothic3sdk"
cmake --build QuickSleep\mod\build --config Release
```

(`QuickSleep\mod`, `QuickSleep\tests`, `QuickSleep\diag` = the folders from `Source`.)
Output: `mod\build\Release\Script_QuickSleep.dll` and `mod\build\tests\Release\QuickSleep_UnitTest.exe`.
On first configure CMake downloads the SDK's pinned dependencies from GitHub (AsmJit, AsmTK, diStorm, EASTL, EABase). The build must be 32-bit (`-A Win32`), Gothic 3 is a 32-bit game.

## 4. Tests

- `QuickSleep_UnitTest.exe` — unit test of the recognition logic with real script lines, and of the F10 page (structure layout, value checks, saving to a sample ini next to the exe); exit code = number of failures.
- `tests\Test-QuickSleep.ps1` — static installation and conflict test (read-only). It checks the Game.dll exports, that the hooked functions are unpatched on disk, that no mod archive overrides the bed entries and that no sleep-limit mod is installed. It also checks other `scripts\*.dll`, `*.asi` and proxy DLLs for references to the hooked functions by name or by address.
  ```powershell
  powershell -ExecutionPolicy Bypass -File tests\Test-QuickSleep.ps1 -GameDir "C:\Games\Gothic 3"
  ```
- `tests\README.md` — in-game checklist (22 items, Russian).

## 5. Source layout

| File | Purpose |
|------|---------|
| `mod\Script_QuickSleep.cpp` | the mod: hooks, bed menu recognition, settings, log, self-check |
| `mod\QuickSleepLogic.h` | SDK-free logic (shared with the unit test) |
| `mod\QuickSleepMenu.h` | SDK-free part of the F10 page: menu entries, value checks, writing the ini |
| `mod\ScriptsMenuApi.h` | interface of Script_ScriptsMenu.dll (in the dev tree shared from `EscEndDialog\mod`; CMake uses a copy next to `CMakeLists.txt` if there is one) |
| `mod\Version.h`, `mod\Script_QuickSleep.rc` | version and VERSIONINFO resource |
| `mod\CMakeLists.txt` | build of the mod and the unit test |
| `diag\` | diagnostic DLL used for the research (log only) |
| `tests\` | unit test, static conflict test, checklist |
