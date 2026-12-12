# DialogHotkeys: how the mod was made and how to build it

## 1. How the reply menu works (research)

Much was already known from EscEndDialog and QuickSleep:
- the reply menu is shown by `gCInfoManager_PS::ShowDialogManager`; on screen it is a `gCHUDListCtrlDialog` list (GFC class `CFFGFCListCtrl`) whose rows carry a `gCInfo_PS*`;
- a mouse click on a row ends in `gCInfoManager_PS::ExecuteDialogInfo(info)`;
- keys read through the engine input (`eCKeyboard::KeyPressed`) reach mods during dialogues (DialogueSkipper, EscEndDialog's ExitHotkey).

The one open question: is the on-screen order the same as `GetAvailableInfo(i)`? The game could sort or filter entries.

**Diagnostic DLL** (`Source\diag\Script_DialogHotkeysDiag.cpp`), changes nothing in the game. It finds the dialogue list by RTTI (the same search as EscEndDialog, `EscEndDialogLocate.h`) and captures its object by hooking the GFC.dll exports `CFFGFCListCtrl::InsertItem`/`DeleteAllItems`, filtered by vtable. At every menu and every digit key it logs both sequences: rows on screen (`GetItemCount`/`GetItemData`) and `GetAvailableInfo`.

**Result** (smith: main menu, teaching submenu, back): the order was identical in every menu. Keys 1–9 and NUM 1–9 are seen by the engine in dialogues (GUI page 6); in trade the page is 5, outside dialogues -1. Quick slots do not fire in dialogues (checked by the player), so the key does not need to be swallowed. The teaching submenu had a paid lesson ("10 LP, 1500 gold") as its first line, hence the safety rule below.

So the mod needs only the exports `GetAvailableInfo` + `ExecuteDialogInfo`: no GFC, no code search.

## 2. How the mod works

Five Game.dll exports are hooked (`mCFunctionHook` from the Gothic 3 SDK):

1. **`StartInfoManager`**: new dialogue; the menu counts as closed, and key states are just read on the next frame (a key held before the talk does not count).
2. **`ShowDialogManager`** (after the original): menu on screen, menu id + 1.
3. **`ExecuteDialogInfo`** (before the original): any choice (mouse, ESC via EscEndDialog, bed via QuickSleep, this mod) closes the current menu.
4. **`OnEndInfoManager`**: dialogue closed.
5. **`OnProcess`** (after the original, every dialogue frame): keys are read with `eCKeyboard::KeyPressed`. When key N is released and passes the rule below, the mod calls `ExecuteDialogInfo(GetAvailableInfo(N-1))`, exactly what a click on row N does.

**Safety rule** (`DialogHotkeysLogic.h`, `SKeyState`): a reply is chosen on key release, only if the key was pressed while the menu with the same id was ready. "Ready" = shown and nothing chosen since, dialogue running and not waiting for a script, dialogue GUI page active (`gEGamePage_Dialog`), no game menu and no F10 scripts menu open. If the menu disappears or changes while the key is held, the press is spent, so one press can never choose a row in the next menu (e.g. a lesson in a submenu).

Other safeguards: named exports only (missing export or failed hook → `install: FAILED`, installed hooks only call the original); a number larger than the row count does nothing; key reading and engine calls are wrapped in SEH.

### Scripts menu page (F10)

As in EscEndDialog and QuickSleep: `ScriptsMenuApi.h`, `RegisterScriptMenu`, `UnregisterScriptMenu` on unload. Three bools (`Enabled`, `Keys 1-9`, `Numpad keys NUM 1-9`), taken over every dialogue frame; Save writes the three `[Main]` keys with `WritePrivateProfileString` (comments stay). ASCII labels: the menu font has no Cyrillic.

## 3. Building from source

Needed: Windows, Visual Studio 2022 Build Tools (workload "Desktop development with C++", MSVC v143, Windows SDK), CMake 3.16+ (part of Build Tools), git.

```powershell
git clone https://github.com/georgeto/gothic3sdk
cd gothic3sdk
git checkout 90bfd344de4510dda7ac9da7461cc7f1eac911f7
cd ..
```

Put the `Source` folder next to it:

```
<folder>\gothic3sdk\
<folder>\DialogHotkeys\mod\        (from Source\mod)
<folder>\DialogHotkeys\tests\      (from Source\tests)
<folder>\DialogHotkeys\diag\       (from Source\diag, optional; also needs EscEndDialog\mod\EscEndDialogLocate.h)
```

and pass the SDK path (`G3SDK_DIR`, default `../../EscEndDialog/gothic3sdk`):

```powershell
cmake -S DialogHotkeys\mod -B DialogHotkeys\mod\build -A Win32 -DG3SDK_DIR="C:/path/gothic3sdk"
cmake --build DialogHotkeys\mod\build --config Release
```

Output: `mod\build\Release\Script_DialogHotkeys.dll` and `mod\build\tests\Release\DialogHotkeys_UnitTest.exe`. On first configure CMake downloads the SDK dependencies from GitHub. The build must be 32-bit (`-A Win32`).

## 4. Tests

- `DialogHotkeys_UnitTest.exe`: unit test of the logic (ini parsing, key → row, the press rule including the paid-lesson submenu scenario). Exit code = number of failures.
- `tests\Test-DialogHotkeys.ps1`: static install/conflict test, read-only (Game.dll exports, hooked functions unpatched on disk, mod installed, no leftover diagnostic DLL, EscEndDialog exit key is not a digit, other DLLs referencing the same functions).
  ```powershell
  powershell -ExecutionPolicy Bypass -File tests\Test-DialogHotkeys.ps1 -GameDir "C:\Games\Gothic 3"
  ```
- `tests\README.md`: in-game checklist.

## 5. Source layout

| File | Purpose |
|------|---------|
| `mod\Script_DialogHotkeys.cpp` | the mod: hooks, key reading, row choice, settings, F10 page, log |
| `mod\DialogHotkeysLogic.h` | logic without the SDK (shared with the unit test) |
| `mod\ScriptsMenuApi.h` | interface of Script_ScriptsMenu.dll (shared file from `EscEndDialog\mod`; a copy next to `CMakeLists.txt` takes precedence) |
| `mod\Version.h`, `mod\Script_DialogHotkeys.rc` | version and VERSIONINFO resource |
| `mod\CMakeLists.txt` | build of the mod and the unit test |
| `diag\` | diagnostic DLL used to check the row order (log only) |
| `tests\` | unit test, static test, checklist |
