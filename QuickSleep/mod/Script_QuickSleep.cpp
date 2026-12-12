// Script_QuickSleep.dll - one click on a bed = "Sleep until the next morning".
//
// How the game behaves without this mod (Game.dll 15.01.2022, CP 1.75.14, verified with Script_QuickSleepDiag):
//   A click on a bed starts a normal dialog session: gCInfoManager_PS::StartInfoManager(PC_Hero, <bed entity>,
//   e.g. G3_Object_Interact_Bed_01) -> ShowDialogManager shows the choice menu. The entries are gCInfo_PS owned by
//   the bed entity (FILLERX293..296) plus "End" (BPANKRATZ30). Each sleep entry has the script line
//   "Sleep player <hour>", hour = 8 (next morning), 12 (noon), 20 (evening), 0 (midnight).
//   A mouse click on an entry calls gCInfoManager_PS::ExecuteDialogInfo(info); the Sleep command advances the clock
//   and the game closes the dialog by itself.
//
// What this mod does:
//   When the menu shown belongs to a non-NPC object and contains an entry of that object with
//   "Sleep player <SleepUntil>" (default 8), the mod remembers that entry and on the next gCInfoManager_PS::OnProcess
//   (next frame, outside the menu-building call chain) calls ExecuteDialogInfo(entry), exactly what a mouse click does.
//   Shift held while clicking the bed: nothing is done, the normal menu stays.
//   At most one automatic choice per dialog session; any doubt -> do nothing (the normal menu stays).
//
// Only exported, named Game.dll functions are used (no raw addresses).
// Settings: Ini\QuickSleep.ini, section [Main] (optional). Log: QuickSleep.log in the game folder.
// If Script_ScriptsMenu.dll is installed, the settings also get a page "QuickSleep" in its in-game menu (F10);
// changes there work at once, "Save" writes them to the ini (see QuickSleepMenu.h).

#include <g3sdk/Game.h>
#include <g3sdk/Script.h>
#include <g3sdk/util/Hook.h>
#include <g3sdk/util/Memory.h>
#include <g3sdk/util/Util.h>

#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "QuickSleepLogic.h"
#include "QuickSleepMenu.h"
#include "Version.h"

namespace
{

FILE *g_pLog = nullptr;
HMODULE g_hSelf = nullptr;

// Settings (Ini\QuickSleep.ini, section [Main]; may be changed later from the F10 menu).
GEBool g_bEnabled = GETrue;
GEInt g_iSleepUntil = 8;    // id1 of the "Sleep" script line: 8 / 12 / 20 / 0
GEInt g_iBypassKey = VK_SHIFT;

// Page in the in-game scripts menu (Script_ScriptsMenu.dll, F10). The menu edits g_MenuValues directly.
void __cdecl MenuSave();
quicksleep::SMenuValues g_MenuValues = {};
scriptsmenu::SScriptMenuVar g_arrMenuVars[quicksleep::EMenuVarCount] = {};
scriptsmenu::SScriptMenu g_Menu = {"QuickSleep", &MenuSave, g_arrMenuVars, quicksleep::EMenuVarCount};
GEBool g_bMenuRegistered = GEFalse;

// State of the current dialog session.
gCInfoManager_PS *g_pPendingMgr = nullptr;
gCInfo_PS *g_pPendingInfo = nullptr;
GEBool g_bHandledThisSession = GEFalse;
GEInt g_iPendingFrames = 0;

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

// --- recognising the bed menu ----------------------------------------------------------------------------------

// True if the info's script contains "Sleep player <g_iSleepUntil>".
GEBool HasWantedSleepLine(gCInfo_PS *a_pInfo)
{
    gCInfoScript_PS *pScript = a_pInfo->InfoScript.GetObject();
    if (!pScript)
        return GEFalse;
    GEInt iCount = pScript->GetCommandCount();
    for (GEInt i = 0; i < iCount; i++)
    {
        gCInfoScriptLine_PS *pLine = pScript->GetCommand(i);
        if (pLine && quicksleep::IsWantedSleepLine(Str(pLine->Command), Str(pLine->Entity1), Str(pLine->ID1),
                                                   g_iSleepUntil))
            return GETrue;
    }
    return GEFalse;
}

gCInfo_PS *FindQuickSleepInfoBody(gCInfoManager_PS *a_pMgr, char *a_strWhy, size_t a_uWhySize)
{
    gCEntity *pPartner = a_pMgr->GetDialogPartner2();
    if (!pPartner)
    {
        std::snprintf(a_strWhy, a_uWhySize, "no dialog partner");
        return nullptr;
    }
    eCEntity const *pEntity = reinterpret_cast<eCEntity const *>(pPartner);
    if (pEntity->GetPropertySet(eEPropertySetType_NPC))
    {
        std::snprintf(a_strWhy, a_uWhySize, "partner '%s' is an NPC", Str(pEntity->GetName()));
        return nullptr;
    }
    bCString const &strPartner = pEntity->GetName();

    GEInt iCount = a_pMgr->GetAvailableInfoCount();
    for (GEInt i = 0; i < iCount; i++)
    {
        gCInfo_PS *pInfo = a_pMgr->GetAvailableInfo(i);
        if (!pInfo)
            continue;
        if (!quicksleep::IsOwnedByPartner(Str(pInfo->Owner), Str(strPartner)))
            continue;
        if (HasWantedSleepLine(pInfo))
            return pInfo;
    }
    std::snprintf(a_strWhy, a_uWhySize, "partner '%s': no entry with 'Sleep player %d'", Str(strPartner),
                  g_iSleepUntil);
    return nullptr;
}

gCInfo_PS *FindQuickSleepInfo(gCInfoManager_PS *a_pMgr, char *a_strWhy, size_t a_uWhySize)
{
    __try
    {
        return FindQuickSleepInfoBody(a_pMgr, a_strWhy, a_uWhySize);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        std::snprintf(a_strWhy, a_uWhySize, "exception while reading the menu");
        return nullptr;
    }
}

GEBool IsStillAvailable(gCInfoManager_PS *a_pMgr, gCInfo_PS *a_pInfo)
{
    GEInt iCount = a_pMgr->GetAvailableInfoCount();
    for (GEInt i = 0; i < iCount; i++)
        if (a_pMgr->GetAvailableInfo(i) == a_pInfo)
            return GETrue;
    return GEFalse;
}

void ClearPending()
{
    g_pPendingMgr = nullptr;
    g_pPendingInfo = nullptr;
    g_iPendingFrames = 0;
}

char const *ModuleOf(GELPCVoid a_pAddress, char *a_strBuffer, DWORD a_uSize);

GELPCVoid g_arrHookTargets[3] = {};
GELPCVoid g_arrOwnJumpDest[3] = {}; // where our own jump pointed right after installing the hook
char const *const g_arrHookNames[3] = {"StartInfoManager", "ShowDialogManager", "OnProcess"};

GELPCVoid JumpDest(GELPCVoid a_pCode)
{
    GEU8 const *p = static_cast<GEU8 const *>(a_pCode);
    if (!p || p[0] != 0xE9)
        return nullptr;
    return p + 5 + *reinterpret_cast<GEI32 const *>(p + 1);
}

// Runtime conflict check, once, at the first bed menu (by then every script DLL has installed its hooks).
// Read-only: reports whether the jump at each hooked function still leads to this DLL or to another mod
// that hooked the same function after us (the SDK hooks chain, so both should still run).
void CheckHookChainOnce()
{
    static GEBool s_bDone = GEFalse;
    if (s_bDone)
        return;
    s_bDone = GETrue;
    for (int i = 0; i < 3; i++)
    {
        if (!g_arrHookTargets[i])
            continue;
        GELPCVoid pDest = JumpDest(g_arrHookTargets[i]);
        if (!pDest)
        {
            Log("selfcheck: ! %s does not start with a jump any more - another mod restored or rewrote it",
                g_arrHookNames[i]);
            continue;
        }
        char strModule[MAX_PATH];
        if (pDest == g_arrOwnJumpDest[i])
            Log("selfcheck:   %s -> own hook (nobody hooked it after us)", g_arrHookNames[i]);
        else
            Log("selfcheck:   %s -> hooked again after us, jump into %s (hooks chain; check the bed still works)",
                g_arrHookNames[i], ModuleOf(pDest, strModule, MAX_PATH));
    }
}

// --- in-game scripts menu (F10) --------------------------------------------------------------------------------

quicksleep::SSettings CurrentSettings()
{
    quicksleep::SSettings s;
    s.bEnabled = g_bEnabled;
    s.iSleepUntil = g_iSleepUntil;
    s.iBypassKey = g_iBypassKey;
    return s;
}

// Takes over what the menu may have changed. Called when a dialog menu is shown (the only place the settings are
// used) and by "Save", so a change works from the next bed click on. Silent while nothing changed.
void SyncMenuSettings()
{
    if (!g_bMenuRegistered)
        return;
    GEInt iTypedHour = g_MenuValues.iSleepUntil;
    GEInt iTypedKey = g_MenuValues.iBypassIndex;
    quicksleep::SSettings s;
    int iFix = quicksleep::ApplyMenuValues(g_MenuValues, s);
    if (iFix & quicksleep::EMenuFix_SleepUntil)
        Log("menu: SleepUntil=%d is not one of 8/12/20/0, using 8", iTypedHour);
    if (iFix & quicksleep::EMenuFix_BypassKey)
        Log("menu: bypass key %d is not 0/1/2 (Shift/Ctrl/Alt), using Shift", iTypedKey);
    if (quicksleep::SameSettings(s, CurrentSettings()))
        return;
    g_bEnabled = s.bEnabled;
    g_iSleepUntil = s.iSleepUntil;
    g_iBypassKey = s.iBypassKey;
    Log("menu: now Enabled=%d SleepUntil=%d BypassKey=%s", static_cast<GEInt>(g_bEnabled), g_iSleepUntil,
        quicksleep::BypassKeyName(g_iBypassKey));
}

// "Save" button of the scripts menu: the three values into Ini\QuickSleep.ini [Main] (comments stay).
void __cdecl MenuSave()
{
    SyncMenuSettings();
    char strPath[MAX_PATH];
    if (!::GetFullPathNameA("Ini\\QuickSleep.ini", MAX_PATH, strPath, nullptr))
        return;
    if (quicksleep::WriteSettingsToIni(strPath, CurrentSettings()))
        Log("menu: saved Enabled=%s SleepUntil=%d BypassKey=%s to Ini\\QuickSleep.ini", g_bEnabled ? "true" : "false",
            g_iSleepUntil, quicksleep::BypassKeyName(g_iBypassKey));
    else
        Log("menu: saving to %s FAILED (error %lu) - the values stay active until the game is closed", strPath,
            ::GetLastError());
}

// Registers the page the way ItemMap and EscEndDialog do: script DLLs load alphabetically (Script_QuickSleep
// before Script_ScriptsMenu), so load the menu DLL first, then call its export. No menu installed -> nothing.
void RegisterMenu()
{
    g_MenuValues = quicksleep::MenuValuesFrom(CurrentSettings());
    quicksleep::FillMenuVars(g_MenuValues, g_arrMenuVars);

    if (::GetFileAttributesA("scripts\\Script_ScriptsMenu.dll") == INVALID_FILE_ATTRIBUTES)
    {
        Log("menu: Script_ScriptsMenu.dll not installed - no page in the scripts menu (F10)");
        return;
    }
    GetScriptAdmin().LoadScriptDLL("Script_ScriptsMenu.dll");
    HMODULE hMenu = ::GetModuleHandleA("Script_ScriptsMenu.dll");
    scriptsmenu::FRegisterScriptMenu pRegister =
        hMenu ? reinterpret_cast<scriptsmenu::FRegisterScriptMenu>(::GetProcAddress(hMenu, "RegisterScriptMenu"))
              : nullptr;
    if (!pRegister)
    {
        Log("menu: Script_ScriptsMenu.dll has no RegisterScriptMenu - no page in the scripts menu");
        return;
    }
    pRegister(&g_Menu);
    g_bMenuRegistered = GETrue;
    Log("menu: page 'QuickSleep' registered in the scripts menu (F10)");
}

// --- hooks -----------------------------------------------------------------------------------------------------

mCFunctionHook Hook_StartInfoManager;
GEBool GE_STDCALL StartInfoManager(gCInfoManager_PS *a_pThis, eCEntity &a_Self, eCEntity &a_Other)
{
    // New dialog session: forget everything from the previous one.
    g_bHandledThisSession = GEFalse;
    ClearPending();
    return Hook_StartInfoManager.GetOriginalFunction(&StartInfoManager)(a_pThis, a_Self, a_Other);
}

mCFunctionHook Hook_ShowDialogManager;
void GE_STDCALL ShowDialogManager(gCInfoManager_PS *a_pThis)
{
    Hook_ShowDialogManager.GetOriginalFunction(&ShowDialogManager)(a_pThis);

    SyncMenuSettings(); // values changed in the F10 menu apply from this click on
    if (!g_bEnabled || g_bHandledThisSession)
        return;

    char strWhy[256] = "";
    gCInfo_PS *pInfo = FindQuickSleepInfo(a_pThis, strWhy, sizeof(strWhy));
    if (!pInfo)
        return; // normal dialogs: silent, nothing done

    GEBool bKeyDown = (::GetAsyncKeyState(g_iBypassKey) & 0x8000) != 0;
    quicksleep::EDecision eDecision = quicksleep::Decide(g_bEnabled, g_bHandledThisSession, bKeyDown);
    g_bHandledThisSession = GETrue;
    CheckHookChainOnce();
    if (eDecision == quicksleep::EDecision_Bypass)
    {
        Log("bed menu: %s held - normal menu shown", quicksleep::BypassKeyName(g_iBypassKey));
        return;
    }
    if (eDecision != quicksleep::EDecision_Execute)
        return;
    g_pPendingMgr = a_pThis;
    g_pPendingInfo = pInfo;
    g_iPendingFrames = 0;
    Log("bed menu: '%s' found, will execute on next frame", Str(pInfo->Name));
}

mCFunctionHook Hook_OnProcess;
void GE_STDCALL OnProcess(gCInfoManager_PS *a_pThis)
{
    Hook_OnProcess.GetOriginalFunction(&OnProcess)(a_pThis);

    if (!g_pPendingInfo || a_pThis != g_pPendingMgr)
        return;

    if (!static_cast<GEBool>(a_pThis->IsRunning))
    {
        Log("pending: dialog no longer running - cancelled");
        ClearPending();
        return;
    }
    if (a_pThis->IsWaitingForScript())
    {
        if (++g_iPendingFrames > 120)
        {
            Log("pending: dialog busy for 120 frames - cancelled, normal menu stays");
            ClearPending();
        }
        return;
    }
    gCInfo_PS *pInfo = g_pPendingInfo;
    if (!IsStillAvailable(a_pThis, pInfo))
    {
        Log("pending: entry no longer in the menu - cancelled");
        ClearPending();
        return;
    }
    ClearPending();
    GEBool bOk = a_pThis->ExecuteDialogInfo(pInfo);
    Log("executed '%s' -> %d", Str(pInfo->Name), static_cast<GEInt>(bOk));
}

// --- install ---------------------------------------------------------------------------------------------------

char const *ModuleOf(GELPCVoid a_pAddress, char *a_strBuffer, DWORD a_uSize)
{
    HMODULE hModule = nullptr;
    a_strBuffer[0] = 0;
    if (::GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                             static_cast<LPCSTR>(a_pAddress), &hModule) &&
        hModule)
    {
        char strPath[MAX_PATH];
        if (::GetModuleFileNameA(hModule, strPath, MAX_PATH))
        {
            char const *p = std::strrchr(strPath, '\\');
            lstrcpynA(a_strBuffer, p ? p + 1 : strPath, a_uSize);
            return a_strBuffer;
        }
    }
    lstrcpynA(a_strBuffer, "<no module>", a_uSize);
    return a_strBuffer;
}

// Report if another DLL already put a jump at the start of the function (the hooks chain, but it is worth knowing).
void ReportForeignHook(GELPCVoid a_pTarget, char const *a_strName)
{
    GELPCVoid pDest = JumpDest(a_pTarget);
    if (!pDest)
        return;
    char strModule[MAX_PATH];
    Log("install: note - %s is already hooked by %s (hooks chain, usually fine)", a_strName,
        ModuleOf(pDest, strModule, MAX_PATH));
}

template <typename F>
GEBool HookThisCall(int a_iIndex, mCFunctionHook &a_Hook, GELPCChar a_strMangled, F a_pFunc, char const *a_strName)
{
    GELPVoid pTarget = PROC_Game(a_strMangled);
    if (!pTarget)
    {
        Log("install: export %s not found in Game.dll", a_strName);
        return GEFalse;
    }
    ReportForeignHook(pTarget, a_strName);
    GEBool bOk = a_Hook.Prepare(pTarget, a_pFunc).ThisCall().Hook();
    if (!bOk)
    {
        Log("install: hook %s FAILED", a_strName);
        return GEFalse;
    }
    g_arrHookTargets[a_iIndex] = pTarget;
    g_arrOwnJumpDest[a_iIndex] = JumpDest(pTarget);
    return GETrue;
}

// Settings file: Ini\QuickSleep.ini, section [Main] (same place and layout as other script mods, so Union+
// can install it from ScriptFiles\Ini and show it in its Scripts tab). Missing file/keys -> defaults.
void ReadSettings()
{
    char strPath[MAX_PATH];
    if (!::GetFullPathNameA("Ini\\QuickSleep.ini", MAX_PATH, strPath, nullptr))
        return;
    if (::GetFileAttributesA(strPath) == INVALID_FILE_ATTRIBUTES)
        Log("settings: %s not found, using defaults", strPath);

    char strValue[64];
    ::GetPrivateProfileStringA("Main", "Enabled", "true", strValue, sizeof(strValue), strPath);
    g_bEnabled = quicksleep::ParseBool(strValue, true);

    ::GetPrivateProfileStringA("Main", "SleepUntil", "8", strValue, sizeof(strValue), strPath);
    GEInt iHour = quicksleep::ParseInt(strValue, -1);
    if (quicksleep::IsValidSleepHour(iHour))
        g_iSleepUntil = iHour;
    else
        Log("settings: SleepUntil='%s' is not one of 8/12/20/0, using 8", strValue);

    ::GetPrivateProfileStringA("Main", "BypassKey", "Shift", strValue, sizeof(strValue), strPath);
    g_iBypassKey = quicksleep::ParseBypassKey(strValue);
    Log("settings: Enabled=%d SleepUntil=%d BypassKey=%s", static_cast<GEInt>(g_bEnabled), g_iSleepUntil,
        quicksleep::BypassKeyName(g_iBypassKey));
}

void Install()
{
    if (!::GetModuleHandleA("Game.dll"))
    {
        Log("install: Game.dll not loaded - mod disabled");
        return;
    }
    ReadSettings();

    // All three must succeed, otherwise undo and stay passive.
    GEBool bOk = HookThisCall(0, Hook_StartInfoManager, "?StartInfoManager@gCInfoManager_PS@@QAE_NAAVeCEntity@@0@Z",
                              &StartInfoManager, "gCInfoManager_PS::StartInfoManager") &&
                 HookThisCall(1, Hook_ShowDialogManager, "?ShowDialogManager@gCInfoManager_PS@@IAEXXZ",
                              &ShowDialogManager, "gCInfoManager_PS::ShowDialogManager") &&
                 HookThisCall(2, Hook_OnProcess, "?OnProcess@gCInfoManager_PS@@UAEXXZ", &OnProcess,
                              "gCInfoManager_PS::OnProcess");
    if (!PROC_Game("?ExecuteDialogInfo@gCInfoManager_PS@@QAE_NPAVgCInfo_PS@@@Z"))
    {
        Log("install: export ExecuteDialogInfo not found");
        bOk = GEFalse;
    }
    if (!bOk)
    {
        // The SDK cannot remove a hook; hooks that did get installed only call the original (g_bEnabled = false).
        g_bEnabled = GEFalse;
        Log("install: FAILED - mod disabled, the game behaves as without it (no page in the scripts menu)");
        return;
    }
    Log("install: ok%s", g_bEnabled ? "" : " (Enabled=false in Ini\\QuickSleep.ini: passive)");
    RegisterMenu(); // only when the hooks are in place: the menu must not switch a failed install on
}

} // namespace

extern "C" __declspec(dllexport) gSScriptInit const *GE_STDCALL ScriptInit(void)
{
    g_pLog = std::fopen("QuickSleep.log", "w");
    Log("Script_QuickSleep " QS_VERSION_STRING);
    Install();
    static gSScriptInit s_ScriptInit;
    return &s_ScriptInit;
}

BOOL APIENTRY DllMain(HMODULE hModule, DWORD dwReason, LPVOID)
{
    if (dwReason == DLL_PROCESS_ATTACH)
    {
        g_hSelf = hModule;
        ::DisableThreadLibraryCalls(hModule);
    }
    else if (dwReason == DLL_PROCESS_DETACH && g_bMenuRegistered)
    {
        // as TimeMultiplier and EscEndDialog do: remove the page if the menu DLL is still loaded
        HMODULE hMenu = ::GetModuleHandleA("Script_ScriptsMenu.dll");
        scriptsmenu::FUnregisterScriptMenu pUnregister =
            hMenu ? reinterpret_cast<scriptsmenu::FUnregisterScriptMenu>(::GetProcAddress(hMenu, "UnregisterScriptMenu"))
                  : nullptr;
        if (pUnregister)
            pUnregister(g_Menu.pName);
    }
    return TRUE;
}
