# EscEndDialog — how it was developed and how to build it

*Русская версия: `DEVELOPMENT_RU.md`.*

## 0. Which Game.dll

The mod uses **internal code** of `Game.dll` that is not exported. It was researched and tested on Community Patch 1.75.14, file version 1.75.20108.14, dated 2022-01-15 (SHA-256 `4728A47B244ADCB0EA2EC3501DB04994909DCFCFF338C7B8075F2B68DD8D6E00`). The addresses below are of that file.

Version 1.0.0 used those addresses as constants. **Since 1.1.0 they are searched at start** (`mod\EscEndDialogLocate.h`), so an update that only moves the code does not need a new build of the mod:
1. the vtables of `gCHUDViewDialog2` and `gCHUDListCtrlDialog` by their RTTI names: type descriptor `.?AV<name>@@` → complete object locator with offset 0 → the vtable that points to it;
2. the ESC handler: the one slot of the `gCHUDViewDialog2` vtable whose code is `push edi / lea edi,[ecx+XX] / call F / mov al,1 / pop edi / ret`, where `F` compares `[info+28h]` (`ConditionType`) with `33h` and `35h` and uses `CFFGFCListCtrl::GetItemCount`, `GetItemData` and `SetSelectionMark` (checked by **import names** of `GFC.dll`). `XX` gives the offset of the list in the view;
3. the click path: the one slot of the `gCHUDListCtrlDialog` vtable whose code is `mov eax,[esp+4] / test / je / mov ecx,[ecx+XX] / test / je / mov [esp+4],eax / jmp E`, where `E` must be the **exported** `gCInfoManager_PS::ExecuteDialogInfo`.

Anything not found, or found more than once, is an error: **nothing is patched**, and the reason is written to `EscEndDialog.log`. A rewritten dialogue code, a changed `ConditionType` offset or another mod that already replaced the ESC handler therefore switch the mod off instead of making it guess. The log says whether the layout found equals CP 1.75.14 (`locate: same layout ...`) or not (`locate: layout differs ...`).

On CP 1.75.14 the search gives: view vtable `0x2D0474`, slot `+0x10C` → `0x808B0`, find-exit `0x9EE40`, list at `this+0x10`; list vtable `0x2D5E14`, slot `+0x108` → `0x9EE20`; `ExecuteDialogInfo` `0x1CCE40`, the same constants 1.0.0 had.

## 1. How the game handles ESC in a dialogue (research)

**Starting point.** In the game ESC moves the highlight to "End" but does not select it; Enter does nothing; only a mouse click works. Community Patch 1.5 removed the old Backspace "abort dialogue", which was a forced break, not the "End" entry. So the goal was to *select the normal entry*, not to abort the dialogue.

**First guess: wrong.** The SDK has `gCDialogManagerCtrl` with `OnKeyDownList` (handles only Enter) and `DoSelectEntry(int)`. Disassembly (`dumpbin /disasm Game.dll`) showed that `DoSelectEntry` does the same as a mouse click: `gCInfoManager_PS::ExecuteDialogInfo(infos[i])`. Yet Enter did not work in game, which was a contradiction.

**Diagnostic DLL v1** (log only, every hook calls the original): it hooked `gCDialogManagerCtrl::OnKeyDownList/Process/DoSelectEntry` and `ExecuteDialogInfo`. Result: only `ExecuteDialogInfo` fired (mouse clicks on "End"); `gCDialogManagerCtrl` was **never called**, so this menu does not draw the choices. The "End" entry turned out to be an ordinary `gCInfo_PS` record `BPANKRATZ30`. The caller of `ExecuteDialogInfo` is Game+`0x9EE20`, a method of the internal class `gCHUDListCtrlDialog` (vtable `0x2D5E14`, a `CFFGFCListCtrl`). Its notify handler at `0x9EE00` reacts only to `LVN_ITEMACTIVATE` (-114) and passes the `gCInfo_PS*` from the item's lParam.

**Diagnostic DLL v2** (`Source\diag\Script_EscEndDialogDiag.cpp`): it hooked the list's notify and activate methods, `CFFGFCDialog/View/Wnd::WindowProc` (keyboard, focus, `WM_COMMAND`, `WM_NOTIFY`), `OnOK/OnCancel`, `CFFGFCListCtrl::SetSelectionMark` and `ExecuteDialogInfo`. Result: ESC (`VK 0x1B`) reaches `gCHUDPageDialog2` and `gCHUDDialogMain2`. On key **release** the game calls `SetSelectionMark(row)` on the `gCHUDListCtrlDialog`: that is the "highlight jumps to End". Enter arrives too, but nothing handles it.

**Internal v1 of the mod** tried to remember the row highlighted while `gCHUDPageDialog2::WindowProc` handled ESC and execute it afterwards. It **did not work**: the highlighting function is not called from inside that WindowProc.

**The real ESC handler** (found in the disassembly by following who calls `SetSelectionMark` here): a virtual method of `gCHUDViewDialog2`, vtable RVA `0x2D0474`, **slot `+0x10C`**, code at `0x808B0`:

```
push edi
lea  edi,[ecx+10h]      ; the choice list (gCHUDListCtrlDialog) at this+0x10
call Game+0x9EE40       ; find the exit entry and highlight it
mov  al,1
```

`Game+0x9EE40` walks the list rows (`GetItemData(i)` = `gCInfo_PS*`) and highlights the first entry whose `ConditionType` (`[info+0x28]`) is 51 (End), 52 (Back) or 53 (BackPrevLevel). So the game already knows the right entry; it just never executes it.

## 2. How the mod works

1. At start (`ScriptInit`): read `Ini\EscEndDialog.ini`, find the code as described in section 0, then replace **one pointer**: vtable slot `gCHUDViewDialog2 +0x10C` → the mod's wrapper. The page is made writable with `VirtualProtect` only for this write and restored right after. No code bytes are patched.
2. On ESC the wrapper calls the original handler (the game highlights the exit entry as usual), then:
   - checks that `this+0x10` really is a `gCHUDListCtrlDialog` (vtable compare);
   - reads the highlighted row (`CFFGFCListCtrl::GetSelectionMark`) and its `gCInfo_PS*` (`GetItemData`);
   - `End` (51) → execute; `Back`/`BackPrevLevel` (52/53) → execute if `EscInSubmenu=true`, else leave it highlighted; anything else → nothing;
   - "execute" = call Game+`0x9EE20(info)`, **the same method a mouse click ends in**, which calls `ExecuteDialogInfo`. The mod adds no logic of its own here, so dialogue scripts behave exactly as with a mouse click.
3. **Self-check** at the first ESC (by then every other script DLL has installed its patches): `SelfCheck.h` compares `Game.dll` and `GFC.dll` in memory with the files on disk. It builds the image as the loader would (sections plus `.reloc` HIGHLOW relocations), skips the import table and `.data`, and logs every modified range: `own patch` (the mod's own slot), `modified by another mod` (normal) or `! CONFLICT` (overlaps code or tables this mod relies on). It only reads memory.

4. **Exit hotkey (`ExitHotkey`, since 1.2.0).** Other script mods (ItemMap, QuickLoot, TimeMultiplier, eCDELocator, G3Fixes, DialogueSkipper) read keys through the engine, not Windows messages: names via `eCKeyboard::GetKeyByName`, state via `eCKeyboard::KeyPressed` / `eCMouse::ButtonPressed`, polled from their own engine component. EscEndDialog does the same: `mCEscEndDialogHotkey` (an `eCEngineComponentBase`, created through the property system and registered with `eCModuleAdmin`, as in the SDK example `Script_RemoteControl`) checks the key every frame. When the key is released while `gCGUIManager::GetActivePage()` is `gEGamePage_Dialog` or `gEGamePage_Trade` (in trade ESC closes the trade window), it calls `gCGUIManager::HandleMessage(WM_KEYUP, VK_ESCAPE, ...)`. The disassembly shows that this is the game's own ESC path for GUI pages (Game+`0x7DE21`: `cmp [wParam],1Bh`, then the open page handles ESC), so from there on everything is the proven ESC path from step 2. Only exported functions are used. The key name is checked by round trip (`GetKeyName(GetKeyByName(name)) == name`); `MOUSE LEFT/RIGHT` are refused. With another key the real ESC must behave as without the mod: right before passing ESC in a dialogue the mod sets a mark (`SHotkeyPending`), the ESC wrapper consumes it and executes only then; without the mark it only lets the game highlight. The log shows the handler runs inside `HandleMessage` (same second), the 0.5 s window only covers a delayed call.

5. **In-game menu (since 1.3.0).** `ScriptsMenuApi.h` describes the undocumented interface of Script_ScriptsMenu.dll, reconstructed from its disassembly and from how TimeMultiplier / ItemMap use it: export `RegisterScriptMenu(SScriptMenu const*)` (__stdcall) with `{name, save callback, vars, count}`; each var is `{label, type, pValue, min, max, step, group}` (0x1C bytes; types 0 bool, 1 int, 2 float, 3 key = engine key code). The menu edits the values directly and calls the callback from its "Save" button. Like ItemMap, the mod first calls `GetScriptAdmin().LoadScriptDLL("Script_ScriptsMenu.dll")` (scripts load alphabetically), only if that file exists. The engine component applies the menu values every frame; `UnregisterScriptMenu` on unload.

The SDK-free settings and decision logic lives in `EscEndDialogLogic.h` and is covered by a unit test.

## 3. Building from source

Requirements: Windows, Visual Studio 2022 Build Tools (workload "Desktop development with C++", MSVC v143, Windows SDK), CMake 3.16+ (shipped with the Build Tools), git.

From the `Source` folder:

```powershell
git clone https://github.com/georgeto/gothic3sdk
git -C gothic3sdk checkout 90bfd344de4510dda7ac9da7461cc7f1eac911f7
cmake -S mod -B mod\build -A Win32
cmake --build mod\build --config Release
```

The SDK may live anywhere else: `-DG3SDK_DIR="C:/path/gothic3sdk"`. The default is the folder `gothic3sdk` next to `mod`.
Output: `mod\build\Release\Script_EscEndDialog.dll`, `mod\build\tests\Release\EscEndDialog_LogicTest.exe`, `EscEndDialog_LocateTest.exe` and `EscEndDialog_UnitTest.exe`.
On first configure CMake downloads the SDK's pinned dependencies from GitHub (AsmJit, AsmTK, diStorm, EASTL, EABase). The build must be 32-bit (`-A Win32`): Gothic 3 is a 32-bit game.

Offline rebuild when the dependencies are already downloaded: add `-DFETCHCONTENT_FULLY_DISCONNECTED=ON -DFETCHCONTENT_SOURCE_DIR_ASMTK=<build>\_deps\asmtk-src -DFETCHCONTENT_SOURCE_DIR_EABASE=<build>\_deps\eabase-src -DFETCHCONTENT_SOURCE_DIR_EASTL=<build>\_deps\eastl-src`.

The diagnostic DLL is built the same way: `cmake -S diag -B diag\build -A Win32`.

## 4. Tests

- `EscEndDialog_LogicTest.exe`: settings parsing and the ESC decision (End/Back/other, `EscInSubmenu`). Exit code = number of failures.
- `EscEndDialog_LocateTest.exe <path\Game.dll>`: the address search on a `Game.dll` file (read into memory, nothing is loaded or executed). It checks the result, the same result when relocated to another base, that a handler moved to another vtable slot is still found, and that changed code, a changed RTTI name, a wrong jump target, a duplicate slot or a missing export are refused. With `--print` it only prints what was found (used by the static test).
- `EscEndDialog_UnitTest.exe <temp folder>`: unit test of the self-check on the system `version.dll`. It compares the DLL with its file and with a modified copy in the temp folder, and only reads memory.
- `tests\Test-EscEndDialog.ps1`: static, read-only test of the installation and of conflicts. It runs the same address search (via `EscEndDialog_LocateTest.exe --print`, or the CP 1.75.14 addresses if that is not built), cross-checks Game.dll (RTTI, slots, bytes, export), the GFC exports, the installed DLL and its version, `Ini\EscEndDialog.ini`, and other `scripts\*.dll`, `*.asi` and proxy DLLs that reference the same addresses or functions.
  ```powershell
  powershell -ExecutionPolicy Bypass -File tests\Test-EscEndDialog.ps1 -GameDir "C:\Games\Gothic 3"
  ```
- `tests\README.md`: in-game checklist (Russian).

## 5. Source layout

| File | Purpose |
|------|---------|
| `mod\Script_EscEndDialog.cpp` | the mod: checks, vtable slot patch, ESC wrapper, settings, log |
| `mod\EscEndDialogLocate.h` | SDK-free search of the game code (RTTI, code patterns, imports/exports) |
| `mod\ScriptsMenuApi.h` | interface of Script_ScriptsMenu.dll (in-game F10 menu) |
| `mod\EscEndDialogLogic.h` | SDK-free settings and decision logic (shared with the unit test) |
| `mod\SelfCheck.h` | runtime conflict check (memory vs. file) |
| `mod\Version.h`, `mod\Script_EscEndDialog.rc` | version and VERSIONINFO resource |
| `mod\CMakeLists.txt` | build of the mod and the unit tests |
| `diag\` | diagnostic DLL v2 used for the research (log only) |
| `tests\` | unit tests, static conflict test, checklist |
| `package\` | texts, Union+ files and `build-release.ps1` that builds the release |

Release: `powershell -ExecutionPolicy Bypass -File package\build-release.ps1 -Author "nick"`.
