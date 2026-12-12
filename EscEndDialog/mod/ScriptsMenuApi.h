// ScriptsMenuApi.h - interface of Script_ScriptsMenu.dll, the in-game settings menu (default key F10).
//
// Not documented; reconstructed from Script_ScriptsMenu.dll and how ItemMap / TimeMultiplier use it:
//   exports  RegisterScriptMenu(SScriptMenu const *)  __stdcall  ("Registered menu: %s (%d vars)" in its log)
//            UnregisterScriptMenu(char const *name)     __stdcall
//            IsMenuOpen()                               returns bool
//   RegisterScriptMenu copies the name (max 0x7F chars) and keeps the pointers: vars and callback must stay valid.
//   The menu edits the values directly through SScriptMenuVar::pValue; the "Save" button calls pfnSave() and
//   the mod writes its ini itself.
//   Var types (draw switch in ScriptsMenu): 0 bool (1 byte), 1 int (step = fStep), 2 float (fMin..fMax, fStep),
//   3 key: int scan code = eCInpShared::eEKeyboardStateOffset (captured from WM_KEYDOWN, ESC cancels capture).
//   pGroup: optional group header, nullptr = none.
// Usage like the other mods: GetScriptAdmin().LoadScriptDLL("Script_ScriptsMenu.dll") (if installed), then
// GetModuleHandle + GetProcAddress. If the menu is not installed, nothing happens.
#pragma once

namespace scriptsmenu
{

enum EVarType
{
    EVarType_Bool = 0,
    EVarType_Int = 1,
    EVarType_Float = 2,
    EVarType_Key = 3
};

struct SScriptMenuVar
{
    char const *pLabel;
    int iType;     // EVarType
    void *pValue;  // bool* / int* / float* / int* (key)
    float fMin;
    float fMax;
    float fStep;
    char const *pGroup;
};

struct SScriptMenu
{
    char const *pName;
    void(__cdecl *pfnSave)();
    SScriptMenuVar *pVars;
    int iVarCount;
};

#if defined(_M_IX86)
static_assert(sizeof(SScriptMenuVar) == 0x1C, "ScriptsMenu var layout (TimeMultiplier: 4 vars in 0x70 bytes)");
static_assert(sizeof(SScriptMenu) == 0x10, "ScriptsMenu menu layout");
#endif

using FRegisterScriptMenu = void(__stdcall *)(SScriptMenu const *);
using FUnregisterScriptMenu = void(__stdcall *)(char const *);

} // namespace scriptsmenu
