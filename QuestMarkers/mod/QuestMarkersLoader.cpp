// QuestMarkers dev loader (hot reload). Built as Script_QuestMarkers.dll into build\dev; not for publishing.
//
// The game loads this DLL; it owns every hook (OnPaint, gCSession::Process, the mouse/camera input hooks) and
// passes each call to the core, QuestMarkers.core.dll (Script_QuestMarkers.cpp built with QM_CORE). The core is
// loaded from a copy (QuestMarkers.core.loaded.dll), so the original can be rebuilt while the game runs. Once a
// second, on gCSession::Process, the loader checks the original's time stamp; when it changed and the file is no
// longer being written, the old core is shut down (map closed, game resumed, images deleted), unloaded, and the new
// one copied and loaded. Without a core every hook just calls the game's function.
//
// Hooks stay in the loader on purpose: a hook is a patch in the game's code that points to a function; if it
// pointed into the core, the first call after unloading would jump into freed memory.

#include <g3sdk/Engine.h>
#include <g3sdk/GFC.h>
#include <g3sdk/Game.h>
#include <g3sdk/Script.h>
#include <g3sdk/util/Hook.h>

#include <cstdarg>
#include <cstdio>

namespace
{

char const *const CORE_FILE = "scripts\\QuestMarkersDev\\QuestMarkers.core.dll";
char const *const CORE_LOADED = "scripts\\QuestMarkersDev\\QuestMarkers.core.loaded.dll";

FILE *g_pLog = nullptr;

void __cdecl LogLine(char const *a_strLine)
{
    if (!g_pLog)
        return;
    std::fputs(a_strLine, g_pLog);
    std::fflush(g_pLog);
}

void Log(char const *a_strFormat, ...)
{
    SYSTEMTIME t;
    ::GetLocalTime(&t);
    char strLine[1024];
    int n = std::snprintf(strLine, sizeof(strLine), "%02d:%02d:%02d  loader: ", t.wHour, t.wMinute, t.wSecond);
    va_list args;
    va_start(args, a_strFormat);
    int m = std::vsnprintf(strLine + n, sizeof(strLine) - n - 2, a_strFormat, args);
    va_end(args);
    n = m < 0 ? n : (n + m < static_cast<int>(sizeof(strLine)) - 2 ? n + m : static_cast<int>(sizeof(strLine)) - 2);
    strLine[n] = '\n';
    strLine[n + 1] = 0;
    LogLine(strLine);
}

// --- core ----------------------------------------------------------------------------------------------------------

typedef void(__cdecl *QMLogFn)(char const *);
struct SCore
{
    HMODULE hModule;
    char const *(__cdecl *Init)(QMLogFn, int);
    void(__cdecl *Shutdown)();
    void(__cdecl *SetActive)(int);
    int(__cdecl *PaintPre)(CFFGFCWnd *);
    void(__cdecl *PaintPost)(CFFGFCWnd *);
    int(__cdecl *BlockSessionMouse)(eCInpShared::eSInputMessage const *);
    int(__cdecl *BlockGuiMouse)(eCInpShared::eSInputMessage const *);
    int(__cdecl *BlockCamera)();
};
SCore g_Core = {};
FILETIME g_ftLoaded = {};
GEBool g_bActive = GEFalse; // the OnPaint hook is installed
DWORD g_dwNextCheck = 0;
int g_iReloads = 0;

GEBool CoreStamp(FILETIME &a_ft, ULONGLONG &a_uAgeMs)
{
    WIN32_FILE_ATTRIBUTE_DATA Data;
    if (!::GetFileAttributesExA(CORE_FILE, GetFileExInfoStandard, &Data))
        return GEFalse;
    a_ft = Data.ftLastWriteTime;
    FILETIME ftNow;
    ::GetSystemTimeAsFileTime(&ftNow);
    ULONGLONG uNow = (static_cast<ULONGLONG>(ftNow.dwHighDateTime) << 32) | ftNow.dwLowDateTime;
    ULONGLONG uFile = (static_cast<ULONGLONG>(a_ft.dwHighDateTime) << 32) | a_ft.dwLowDateTime;
    a_uAgeMs = uNow > uFile ? (uNow - uFile) / 10000 : 0;
    return GETrue;
}

template <typename F>
GEBool Resolve(HMODULE a_h, char const *a_strName, F &a_pfn)
{
    a_pfn = reinterpret_cast<F>(::GetProcAddress(a_h, a_strName));
    if (!a_pfn)
        Log("core export %s missing", a_strName);
    return a_pfn != nullptr;
}

void UnloadCore()
{
    if (!g_Core.hModule)
        return;
    __try
    {
        g_Core.Shutdown();
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        Log("exception 0x%08X in core shutdown", GetExceptionCode());
    }
    HMODULE h = g_Core.hModule;
    g_Core = {}; // hooks pass through from now on
    ::FreeLibrary(h);
}

GEBool LoadCore()
{
    FILETIME ft;
    ULONGLONG uAge;
    if (!CoreStamp(ft, uAge))
    {
        Log("%s not found - QuestMarkers does nothing until it is built", CORE_FILE);
        return GEFalse;
    }
    if (!::CopyFileA(CORE_FILE, CORE_LOADED, FALSE))
    {
        Log("copy to %s failed (error %lu)", CORE_LOADED, ::GetLastError());
        return GEFalse;
    }
    HMODULE h = ::LoadLibraryA(CORE_LOADED);
    if (!h)
    {
        Log("LoadLibrary %s failed (error %lu)", CORE_LOADED, ::GetLastError());
        return GEFalse;
    }
    SCore Core = {};
    Core.hModule = h;
    GEBool bOk = Resolve(h, "QM_Init", Core.Init) & Resolve(h, "QM_Shutdown", Core.Shutdown) &
                 Resolve(h, "QM_SetActive", Core.SetActive) & Resolve(h, "QM_PaintPre", Core.PaintPre) &
                 Resolve(h, "QM_PaintPost", Core.PaintPost) &
                 Resolve(h, "QM_BlockSessionMouse", Core.BlockSessionMouse) &
                 Resolve(h, "QM_BlockGuiMouse", Core.BlockGuiMouse) & Resolve(h, "QM_BlockCamera", Core.BlockCamera);
    if (!bOk)
    {
        ::FreeLibrary(h);
        return GEFalse;
    }
    char const *strVersion = "?";
    __try
    {
        strVersion = Core.Init(&LogLine, g_bActive ? 1 : 0);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        Log("exception 0x%08X in core init - core not used", GetExceptionCode());
        ::FreeLibrary(h);
        return GEFalse;
    }
    g_Core = Core;
    g_ftLoaded = ft;
    Log("core %s active (load #%d)", strVersion, g_iReloads + 1);
    ++g_iReloads;
    return GETrue;
}

// once a second: a newer core that is no longer being written (1.5 s old) replaces the loaded one
void CheckReload()
{
    DWORD dwNow = ::GetTickCount();
    if (static_cast<int>(dwNow - g_dwNextCheck) < 0)
        return;
    g_dwNextCheck = dwNow + 1000;
    FILETIME ft;
    ULONGLONG uAge;
    if (!CoreStamp(ft, uAge) || ::CompareFileTime(&ft, &g_ftLoaded) == 0 || uAge < 1500)
        return;
    Log("core file changed - reloading");
    UnloadCore();
    if (!LoadCore())
        g_ftLoaded = ft; // do not retry the same broken file every second
}

// --- hooks ---------------------------------------------------------------------------------------------------------

mCFunctionHook Hook_OnPaint;
void GE_STDCALL OnPaint(CFFGFCWnd *a_pThis)
{
    GEBool bSkip = GEFalse;
    if (g_Core.hModule)
        bSkip = g_Core.PaintPre(a_pThis) != 0;
    if (!bSkip)
        Hook_OnPaint.GetOriginalFunction(&OnPaint)(a_pThis);
    if (g_Core.hModule)
        g_Core.PaintPost(a_pThis);
}

template <typename F>
GEBool HookExport(mCFunctionHook &a_Hook, char const *a_strDll, char const *a_strName, F a_pDetour)
{
    HMODULE h = ::GetModuleHandleA(a_strDll);
    GELPVoid p = h ? reinterpret_cast<GELPVoid>(::GetProcAddress(h, a_strName)) : nullptr;
    if (!p || !a_Hook.Prepare(p, a_pDetour).ThisCall().Hook())
    {
        Log("hook %s!%s FAILED", a_strDll, a_strName);
        return GEFalse;
    }
    return GETrue;
}

// OnPaint is hooked on the first gCSession::Process, after every script DLL hooked it (outermost = runs first)
mCFunctionHook Hook_Process;
GEBool g_bPaintHookTried = GEFalse;
void GE_STDCALL Process(gCSession *a_pThis)
{
    if (!g_bPaintHookTried)
    {
        g_bPaintHookTried = GETrue;
        g_bActive = HookExport(Hook_OnPaint, "GFC.dll", "?OnPaint@CFFGFCWnd@@UAEXXZ", &OnPaint);
        Log("OnPaint %s", g_bActive ? "hooked after all script DLLs were loaded" : "NOT hooked");
        if (g_Core.hModule)
            g_Core.SetActive(g_bActive ? 1 : 0);
    }
    CheckReload();
    Hook_Process.GetOriginalFunction(&Process)(a_pThis);
}

mCFunctionHook Hook_SessionOnMouse;
GEInt GE_STDCALL SessionOnMouse(gCSession *a_pThis, eCInpShared::eSInputMessage const &a_Msg)
{
    if (g_Core.hModule && g_Core.BlockSessionMouse(&a_Msg))
        return 0;
    return Hook_SessionOnMouse.GetOriginalFunction(&SessionOnMouse)(a_pThis, a_Msg);
}

mCFunctionHook Hook_GuiOnMouse;
GEInt GE_STDCALL GuiOnMouse(eCGUIManager *a_pThis, eCInpShared::eSInputMessage const &a_Msg)
{
    if (g_Core.hModule && g_Core.BlockGuiMouse(&a_Msg))
        return 0;
    return Hook_GuiOnMouse.GetOriginalFunction(&GuiOnMouse)(a_pThis, a_Msg);
}

mCFunctionHook Hook_CameraOnAction;
GEInt GE_STDCALL CameraOnAction(gCCameraAI_PS *a_pThis, eCInpShared::eSGameKeyMessage const &a_Msg)
{
    if (g_Core.hModule && g_Core.BlockCamera())
        return 0;
    return Hook_CameraOnAction.GetOriginalFunction(&CameraOnAction)(a_pThis, a_Msg);
}

void Install()
{
    if (!HookExport(Hook_Process, "Game.dll", "?Process@gCSession@@UAEXXZ", &Process))
    {
        Log("without the Process hook there is no OnPaint hook and no reload - QuestMarkers does nothing");
        return;
    }
    HookExport(Hook_SessionOnMouse, "Game.dll", "?OnMouse@gCSession@@MAEHABUeSInputMessage@eCInpShared@@@Z",
               &SessionOnMouse);
    HookExport(Hook_GuiOnMouse, "Engine.dll", "?OnMouse@eCGUIManager@@UAEHABUeSInputMessage@eCInpShared@@@Z",
               &GuiOnMouse);
    HookExport(Hook_CameraOnAction, "Game.dll", "?OnAction@gCCameraAI_PS@@UAEHABUeSGameKeyMessage@eCInpShared@@@Z",
               &CameraOnAction);
    LoadCore();
}

} // namespace

extern "C" __declspec(dllexport) gSScriptInit const *GE_STDCALL ScriptInit(void)
{
    g_pLog = std::fopen("QuestMarkers.log", "w");
    Log("Script_QuestMarkers dev loader (hot reload of %s)", CORE_FILE);
    Install();
    static gSScriptInit s_ScriptInit;
    return &s_ScriptInit;
}

BOOL APIENTRY DllMain(HMODULE hModule, DWORD dwReason, LPVOID)
{
    if (dwReason == DLL_PROCESS_ATTACH)
        ::DisableThreadLibraryCalls(hModule);
    return TRUE;
}
