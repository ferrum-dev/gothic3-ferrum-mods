// Script_DialogHotkeys.dll - keys 1..9 (and NUM 1..NUM 9) choose dialogue reply 1..9.
//
// How the game behaves without this mod (Game.dll CP 1.75.14, 15.01.2022; verified with diag\Script_DialogHotkeysDiag):
//   gCInfoManager_PS::ShowDialogManager shows the choice menu. Its rows on screen are, in the same order,
//   gCInfoManager_PS::GetAvailableInfo(0..n-1). A mouse click on a row calls ExecuteDialogInfo(info).
//   The keys 1..9 reach the engine keyboard during a dialogue, and the game itself does nothing with them there
//   (quick slots do not work in dialogues - checked by the player).
//
// What this mod does:
//   Every frame of a dialogue (gCInfoManager_PS::OnProcess) it reads the keys through the engine keyboard.
//   When key N is released, and it was pressed while the same menu was already on screen, it calls
//   ExecuteDialogInfo(GetAvailableInfo(N-1)) - exactly what a mouse click on row N does. Rules in DialogHotkeysLogic.h.
//   "Menu on screen" = ShowDialogManager was called and no entry was executed since (by a click, ESC, another mod
//   or this mod), the dialogue runs and waits for no script, the dialogue page is active, no game menu and no
//   scripts menu (F10) is open.
//
// Only exported, named Game.dll / Engine.dll functions are used (no raw addresses).
// Settings: Ini\DialogHotkeys.ini, section [Main] (optional). Log: DialogHotkeys.log in the game folder.
// If Script_ScriptsMenu.dll is installed, the settings also get a page "DialogHotkeys" in its menu (F10).

#include <g3sdk/Game.h>
#include <g3sdk/Script.h>
#include <g3sdk/util/Hook.h>
#include <g3sdk/util/Memory.h>
#include <g3sdk/util/Util.h>

#include <cstdarg>
#include <cstdio>
#include <cstring>

#include "DialogHotkeysLogic.h"
#include "ScriptsMenuApi.h"
#include "Version.h"

namespace
{

FILE *g_pLog = nullptr;

dialoghotkeys::SSettings g_Settings = dialoghotkeys::DefaultSettings();
GEBool g_bInstalled = GEFalse;

// Menu state.
GEBool g_bMenuShown = GEFalse; // ShowDialogManager called, nothing executed since
unsigned g_uMenuId = 0;        // +1 at every ShowDialogManager
GEBool g_bResync = GETrue;     // next poll: take the key states over without acting (new dialogue)

// Keys.
eCInpShared::eEKeyboardStateOffset g_arrKeys[dialoghotkeys::EKeyCount] = {};
dialoghotkeys::SKeyState g_arrKeyState[dialoghotkeys::EKeyCount] = {};
GEBool g_bKeysResolved = GEFalse;

// Page in the scripts menu (F10). The menu edits these values directly; bool = 1 byte (menu type 0).
void __cdecl MenuSave();
bool g_bMenuEnabled = true;
bool g_bMenuDigits = true;
bool g_bMenuNumpad = true;
scriptsmenu::SScriptMenuVar g_arrMenuVars[] = {
    {"Enabled (keys choose dialogue replies)", scriptsmenu::EVarType_Bool, &g_bMenuEnabled, 0.0f, 0.0f, 0.0f, nullptr},
    {"Keys 1-9", scriptsmenu::EVarType_Bool, &g_bMenuDigits, 0.0f, 0.0f, 0.0f, nullptr},
    {"Numpad keys NUM 1-9", scriptsmenu::EVarType_Bool, &g_bMenuNumpad, 0.0f, 0.0f, 0.0f, nullptr},
};
scriptsmenu::SScriptMenu g_Menu = {"DialogHotkeys", &MenuSave, g_arrMenuVars,
                                   static_cast<int>(sizeof(g_arrMenuVars) / sizeof(g_arrMenuVars[0]))};
GEBool g_bMenuRegistered = GEFalse;

typedef bool(__cdecl *FIsScriptsMenuOpen)();
FIsScriptsMenuOpen g_pIsScriptsMenuOpen = nullptr;

void Log(char const *a_strFormat, ...)
{
    if (!g_pLog)
        return;
    SYSTEMTIME t;
    ::GetLocalTime(&t);
    std::fprintf(g_pLog, "%02d:%02d:%02d  ", t.wHour, t.wMinute, t.wSecond);
    va_list args;
    va_start(args, a_strFormat);
    std::vfprintf(g_pLog, a_strFormat, args);
    va_end(args);
    std::fputc('\n', g_pLog);
    std::fflush(g_pLog);
}

char const *Str(bCString const &a_str)
{
    GELPCChar p = a_str.GetText();
    return p ? p : "";
}

// --- settings / F10 menu ---------------------------------------------------------------------------------------

void LogSettings(char const *a_strPrefix)
{
    Log("%s Enabled=%d DigitKeys=%d NumpadKeys=%d", a_strPrefix, static_cast<GEInt>(g_Settings.bEnabled),
        static_cast<GEInt>(g_Settings.bDigitKeys), static_cast<GEInt>(g_Settings.bNumpadKeys));
}

// Takes over what the menu changed (called every dialogue frame and by "Save"). Silent while nothing changed.
void SyncMenuSettings()
{
    if (!g_bMenuRegistered)
        return;
    dialoghotkeys::SSettings s = {g_bMenuEnabled, g_bMenuDigits, g_bMenuNumpad};
    if (dialoghotkeys::SameSettings(s, g_Settings))
        return;
    g_Settings = s;
    LogSettings("menu: now");
}

void __cdecl MenuSave()
{
    SyncMenuSettings();
    char strPath[MAX_PATH];
    if (!::GetFullPathNameA("Ini\\DialogHotkeys.ini", MAX_PATH, strPath, nullptr))
        return;
    bool bOk = ::WritePrivateProfileStringA("Main", "Enabled", g_Settings.bEnabled ? "true" : "false", strPath) != 0;
    bOk = ::WritePrivateProfileStringA("Main", "DigitKeys", g_Settings.bDigitKeys ? "true" : "false", strPath) != 0 &&
          bOk;
    bOk = ::WritePrivateProfileStringA("Main", "NumpadKeys", g_Settings.bNumpadKeys ? "true" : "false", strPath) != 0 &&
          bOk;
    if (bOk)
        LogSettings("menu: saved to Ini\\DialogHotkeys.ini:");
    else
        Log("menu: saving to %s FAILED (error %lu) - the values stay active until the game is closed", strPath,
            ::GetLastError());
}

// Same way as ItemMap / EscEndDialog / QuickSleep: script DLLs load alphabetically, so load the menu DLL first.
void RegisterMenu()
{
    g_bMenuEnabled = g_Settings.bEnabled;
    g_bMenuDigits = g_Settings.bDigitKeys;
    g_bMenuNumpad = g_Settings.bNumpadKeys;
    if (::GetFileAttributesA("scripts\\Script_ScriptsMenu.dll") == INVALID_FILE_ATTRIBUTES)
    {
        Log("menu: Script_ScriptsMenu.dll not installed - no page in the scripts menu (F10)");
        return;
    }
    GetScriptAdmin().LoadScriptDLL("Script_ScriptsMenu.dll");
    HMODULE hMenu = ::GetModuleHandleA("Script_ScriptsMenu.dll");
    if (!hMenu)
        return;
    g_pIsScriptsMenuOpen = reinterpret_cast<FIsScriptsMenuOpen>(::GetProcAddress(hMenu, "IsMenuOpen"));
    scriptsmenu::FRegisterScriptMenu pRegister =
        reinterpret_cast<scriptsmenu::FRegisterScriptMenu>(::GetProcAddress(hMenu, "RegisterScriptMenu"));
    if (!pRegister)
    {
        Log("menu: Script_ScriptsMenu.dll has no RegisterScriptMenu - no page in the scripts menu");
        return;
    }
    pRegister(&g_Menu);
    g_bMenuRegistered = GETrue;
    Log("menu: page 'DialogHotkeys' registered in the scripts menu (F10)");
}

void ReadSettings()
{
    char strPath[MAX_PATH];
    if (!::GetFullPathNameA("Ini\\DialogHotkeys.ini", MAX_PATH, strPath, nullptr))
        return;
    if (::GetFileAttributesA(strPath) == INVALID_FILE_ATTRIBUTES)
        Log("settings: %s not found, using defaults", strPath);
    char strValue[64];
    ::GetPrivateProfileStringA("Main", "Enabled", "true", strValue, sizeof(strValue), strPath);
    g_Settings.bEnabled = dialoghotkeys::ParseBool(strValue, true);
    ::GetPrivateProfileStringA("Main", "DigitKeys", "true", strValue, sizeof(strValue), strPath);
    g_Settings.bDigitKeys = dialoghotkeys::ParseBool(strValue, true);
    ::GetPrivateProfileStringA("Main", "NumpadKeys", "true", strValue, sizeof(strValue), strPath);
    g_Settings.bNumpadKeys = dialoghotkeys::ParseBool(strValue, true);
    LogSettings("settings:");
}

// --- keys ------------------------------------------------------------------------------------------------------

void ResolveKeys()
{
    g_bKeysResolved = GETrue;
    __try
    {
        eCKeyboard &Keyboard = eCApplication::GetInstance().GetKeyboard();
        for (int i = 0; i < dialoghotkeys::EKeyCount; i++)
        {
            g_arrKeys[i] = Keyboard.GetKeyByName(bCString(dialoghotkeys::KeyName(i)));
            if (static_cast<GEInt>(g_arrKeys[i]) <= 0)
                Log("keys: engine does not know key '%s' - it is ignored", dialoghotkeys::KeyName(i));
        }
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        Log("keys: exception while resolving key names - keys disabled");
        for (int i = 0; i < dialoghotkeys::EKeyCount; i++)
            g_arrKeys[i] = static_cast<eCInpShared::eEKeyboardStateOffset>(0);
    }
}

GEBool KeyDown(eCInpShared::eEKeyboardStateOffset a_enuKey)
{
    __try
    {
        return eCApplication::GetInstance().GetKeyboard().KeyPressed(a_enuKey);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return GEFalse;
    }
}

static_assert(gEGamePage_Dialog == 6, "gEGamePage_Dialog");

// The dialogue page is the active GUI page and no game menu / scripts menu is open.
GEBool DialogPageActive()
{
    __try
    {
        gCGUIManager *pGui = gCSession::GetInstance().GetGUIManager();
        if (!pGui || pGui->IsMenuOpen() || pGui->GetActivePage() != gEGamePage_Dialog)
            return GEFalse;
        if (g_pIsScriptsMenuOpen && g_pIsScriptsMenuOpen())
            return GEFalse;
        return GETrue;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return GEFalse;
    }
}

GEBool MenuReady(gCInfoManager_PS *a_pMgr)
{
    if (!g_bMenuShown || !static_cast<GEBool>(a_pMgr->IsRunning) || a_pMgr->IsWaitingForScript())
        return GEFalse;
    return DialogPageActive();
}

// Executes row a_iRow of the menu, like a mouse click on it.
void ChooseRow(gCInfoManager_PS *a_pMgr, int a_iKey)
{
    int const iRow = dialoghotkeys::RowOfKey(a_iKey);
    GEInt iCount = a_pMgr->GetAvailableInfoCount();
    if (dialoghotkeys::DecideRow(iRow, iCount) != dialoghotkeys::EChoice_Execute)
    {
        Log("key %s: the menu has only %d entries - nothing done", dialoghotkeys::KeyName(a_iKey), iCount);
        return;
    }
    gCInfo_PS *pInfo = a_pMgr->GetAvailableInfo(iRow);
    if (!pInfo)
    {
        Log("key %s: entry %d is empty - nothing done", dialoghotkeys::KeyName(a_iKey), iRow + 1);
        return;
    }
    Log("key %s: choosing entry %d of %d '%s'", dialoghotkeys::KeyName(a_iKey), iRow + 1, iCount, Str(pInfo->Name));
    GEBool bOk = a_pMgr->ExecuteDialogInfo(pInfo); // clears g_bMenuShown through the hook below
    if (!bOk)
        Log("key %s: ExecuteDialogInfo returned false", dialoghotkeys::KeyName(a_iKey));
}

void PollKeysBody(gCInfoManager_PS *a_pMgr)
{
    if (!g_bKeysResolved)
    {
        ResolveKeys();
        Log("poll: first dialogue frame - keys are read from now on");
    }

    GEBool const bReady = MenuReady(a_pMgr);
    bool const bResync = g_bResync != GEFalse;
    g_bResync = GEFalse;

    int iFire = -1;
    for (int i = 0; i < dialoghotkeys::EKeyCount; i++)
    {
        if (static_cast<GEInt>(g_arrKeys[i]) <= 0)
            continue;
        bool const bDown = KeyDown(g_arrKeys[i]) != GEFalse;
        if (bResync)
        {
            g_arrKeyState[i].bDown = bDown;
            g_arrKeyState[i].bArmed = false;
            continue;
        }
        bool const bUse = dialoghotkeys::KeyEnabled(g_Settings, i);
        if (g_arrKeyState[i].Update(bDown, bUse && bReady, g_uMenuId) && iFire < 0)
            iFire = i;
    }
    if (iFire >= 0)
        ChooseRow(a_pMgr, iFire);
}

void PollKeys(gCInfoManager_PS *a_pMgr)
{
    __try
    {
        PollKeysBody(a_pMgr);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        static int s_iCount = 0;
        if (s_iCount++ < 5)
            Log("poll: exception - ignored");
    }
}

// --- hooks -----------------------------------------------------------------------------------------------------

mCFunctionHook Hook_StartInfoManager;
GEBool GE_STDCALL StartInfoManager(gCInfoManager_PS *a_pThis, eCEntity &a_Self, eCEntity &a_Other)
{
    g_bMenuShown = GEFalse;
    g_bResync = GETrue; // keys held when the dialogue starts do not count
    return Hook_StartInfoManager.GetOriginalFunction(&StartInfoManager)(a_pThis, a_Self, a_Other);
}

mCFunctionHook Hook_ShowDialogManager;
void GE_STDCALL ShowDialogManager(gCInfoManager_PS *a_pThis)
{
    Hook_ShowDialogManager.GetOriginalFunction(&ShowDialogManager)(a_pThis);
    g_bMenuShown = GETrue;
    g_uMenuId++;
}

mCFunctionHook Hook_ExecuteDialogInfo;
GEBool GE_STDCALL ExecuteDialogInfo(gCInfoManager_PS *a_pThis, gCInfo_PS *a_pInfo)
{
    g_bMenuShown = GEFalse; // any choice (mouse, ESC, other mods, this mod) closes the current menu
    return Hook_ExecuteDialogInfo.GetOriginalFunction(&ExecuteDialogInfo)(a_pThis, a_pInfo);
}

mCFunctionHook Hook_OnEndInfoManager;
void GE_STDCALL OnEndInfoManager(gCInfoManager_PS *a_pThis)
{
    g_bMenuShown = GEFalse;
    Hook_OnEndInfoManager.GetOriginalFunction(&OnEndInfoManager)(a_pThis);
}

mCFunctionHook Hook_OnProcess;
void GE_STDCALL OnProcess(gCInfoManager_PS *a_pThis)
{
    Hook_OnProcess.GetOriginalFunction(&OnProcess)(a_pThis);
    if (!g_bInstalled)
        return;
    SyncMenuSettings();
    if (!static_cast<GEBool>(a_pThis->IsRunning))
    {
        g_bResync = GETrue;
        return;
    }
    PollKeys(a_pThis);
}

// --- install ---------------------------------------------------------------------------------------------------

template <typename F>
GEBool HookThisCall(mCFunctionHook &a_Hook, GELPCChar a_strMangled, F a_pFunc, char const *a_strName)
{
    GELPVoid pTarget = PROC_Game(a_strMangled);
    if (!pTarget)
    {
        Log("install: export %s not found in Game.dll", a_strName);
        return GEFalse;
    }
    if (static_cast<GEU8 const *>(pTarget)[0] == 0xE9)
        Log("install: note - %s is already hooked by another mod (hooks chain, usually fine)", a_strName);
    if (!a_Hook.Prepare(pTarget, a_pFunc).ThisCall().Hook())
    {
        Log("install: hook %s FAILED", a_strName);
        return GEFalse;
    }
    return GETrue;
}

void Install()
{
    if (!::GetModuleHandleA("Game.dll"))
    {
        Log("install: Game.dll not loaded - mod disabled");
        return;
    }
    ReadSettings();
    if (!PROC_Game("?ExecuteDialogInfo@gCInfoManager_PS@@QAE_NPAVgCInfo_PS@@@Z") ||
        !PROC_Game("?GetAvailableInfo@gCInfoManager_PS@@QAEPAVgCInfo_PS@@H@Z") ||
        !PROC_Game("?IsWaitingForScript@gCInfoManager_PS@@QAE_NXZ"))
    {
        Log("install: a needed Game.dll export is missing - mod disabled");
        return;
    }
    // All five must succeed, otherwise the installed hooks only call the original (g_bInstalled stays false).
    GEBool bOk =
        HookThisCall(Hook_StartInfoManager, "?StartInfoManager@gCInfoManager_PS@@QAE_NAAVeCEntity@@0@Z",
                     &StartInfoManager, "gCInfoManager_PS::StartInfoManager") &&
        HookThisCall(Hook_ShowDialogManager, "?ShowDialogManager@gCInfoManager_PS@@IAEXXZ", &ShowDialogManager,
                     "gCInfoManager_PS::ShowDialogManager") &&
        HookThisCall(Hook_ExecuteDialogInfo, "?ExecuteDialogInfo@gCInfoManager_PS@@QAE_NPAVgCInfo_PS@@@Z",
                     &ExecuteDialogInfo, "gCInfoManager_PS::ExecuteDialogInfo") &&
        HookThisCall(Hook_OnEndInfoManager, "?OnEndInfoManager@gCInfoManager_PS@@QAEXXZ", &OnEndInfoManager,
                     "gCInfoManager_PS::OnEndInfoManager") &&
        HookThisCall(Hook_OnProcess, "?OnProcess@gCInfoManager_PS@@UAEXXZ", &OnProcess,
                     "gCInfoManager_PS::OnProcess");
    if (!bOk)
    {
        Log("install: FAILED - mod disabled, the game behaves as without it");
        return;
    }
    g_bInstalled = GETrue;
    Log("install: ok%s", g_Settings.bEnabled ? "" : " (Enabled=false: passive until switched on in F10)");
    RegisterMenu();
}

} // namespace

extern "C" __declspec(dllexport) gSScriptInit const *GE_STDCALL ScriptInit(void)
{
    g_pLog = std::fopen("DialogHotkeys.log", "w");
    Log("Script_DialogHotkeys " DH_VERSION_STRING);
    Install();
    static gSScriptInit s_ScriptInit;
    return &s_ScriptInit;
}

BOOL APIENTRY DllMain(HMODULE hModule, DWORD dwReason, LPVOID)
{
    if (dwReason == DLL_PROCESS_ATTACH)
        ::DisableThreadLibraryCalls(hModule);
    else if (dwReason == DLL_PROCESS_DETACH && g_bMenuRegistered)
    {
        HMODULE hMenu = ::GetModuleHandleA("Script_ScriptsMenu.dll");
        scriptsmenu::FUnregisterScriptMenu pUnregister =
            hMenu ? reinterpret_cast<scriptsmenu::FUnregisterScriptMenu>(::GetProcAddress(hMenu, "UnregisterScriptMenu"))
                  : nullptr;
        if (pUnregister)
            pUnregister(g_Menu.pName);
    }
    return TRUE;
}
