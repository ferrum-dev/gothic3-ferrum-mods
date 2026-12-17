// Script_AutoLoad.dll - loads the newest save by itself as soon as the main menu is up after start (Shift = stay).
//
// How the game loads (Game.dll 15.01.2022, CP 1.75.14, disassembled):
//   Quick load (gCGUIManager::HandleKey, gESessionKey_QuickLoad) and the "Load" page both call one internal,
//   unexported function gCHUDFileManager::LoadGame(gCHUDFileManager *, bCString const &name) (stdcall, 2 args).
//   name is the save's base name without extension: "QuickSave", "G3_World_01_0554", ...
//   It refuses ("Main menu is not attached", "No world active", ...) before it changes anything, so a call at a
//   wrong moment only writes a warning into the engine log. The manager is a function-local static returned by an
//   unexported getter, which both callers call right before LoadGame: call GetFM; push eax; call LoadGame.
//
// How this mod finds them (no fixed addresses):
//   LoadGame = the function that pushes the string "gCHUDFileManager::LoadGame -> Main menu is not attached.".
//   GetFM    = the call right before each "push eax; call LoadGame"; all call sites must agree.
//
// What it does:
//   Hooks eCApplication::Process (Engine.dll export, once per frame). Once per game start, when the main menu is
//   attached to the file manager (manager+4 != 0) for DelayFrames frames in a row and no game is running,
//   it calls LoadGame(<save>). Holding BypassKey (default Shift) at that moment skips it: the menu stays.
//
// Settings: Ini\AutoLoad.ini [Main] Enabled, Save (Latest | QuickSave | <base name>), DelayFrames, BypassKey.
// Log: AutoLoad.log in the game folder.

#include <g3sdk/Game.h>
#include <g3sdk/Script.h>
#include <g3sdk/util/Hook.h>
#include <g3sdk/util/Memory.h>
#include <g3sdk/util/Util.h>

#include <shlobj.h>

#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "AutoLoadLogic.h"
#include "Version.h"

namespace
{

FILE *g_pLog = nullptr;

// Settings
GEBool g_bEnabled = GETrue;
char g_strSave[MAX_PATH] = "Latest";
GEInt g_iDelayFrames = 30;
GEInt g_iBypassKey = VK_SHIFT;

// Found in Game.dll
typedef GEBool(GE_STDCALL *FLoadGame)(GELPVoid a_pFileManager, bCString const *a_pName);
typedef GELPVoid(__cdecl *FGetFileManager)();
FLoadGame g_pLoadGame = nullptr;
FGetFileManager g_pGetFileManager = nullptr;

// State
autoload::SState g_State;

void Log(char const *a_strFormat, ...)
{
    if (!g_pLog)
        return;
    SYSTEMTIME t;
    ::GetLocalTime(&t);
    std::fprintf(g_pLog, "%02d:%02d:%02d.%03d  ", t.wHour, t.wMinute, t.wSecond, t.wMilliseconds);
    va_list args;
    va_start(args, a_strFormat);
    std::vfprintf(g_pLog, a_strFormat, args);
    va_end(args);
    std::fputc('\n', g_pLog);
    std::fflush(g_pLog);
}

// --- finding the functions in Game.dll -------------------------------------------------------------------------

struct SImage
{
    GEU8 const *pBase = nullptr;
    GEU8 const *pText = nullptr;
    GEU32 uTextSize = 0;
    GEU8 const *pAll = nullptr; // whole image
    GEU32 uSize = 0;
};

GEBool GetImage(char const *a_strModule, SImage &a_Image)
{
    HMODULE h = ::GetModuleHandleA(a_strModule);
    if (!h)
        return GEFalse;
    GEU8 const *pBase = reinterpret_cast<GEU8 const *>(h);
    IMAGE_DOS_HEADER const *pDos = reinterpret_cast<IMAGE_DOS_HEADER const *>(pBase);
    IMAGE_NT_HEADERS32 const *pNt = reinterpret_cast<IMAGE_NT_HEADERS32 const *>(pBase + pDos->e_lfanew);
    a_Image.pBase = pBase;
    a_Image.pAll = pBase;
    a_Image.uSize = pNt->OptionalHeader.SizeOfImage;
    IMAGE_SECTION_HEADER const *pSec = IMAGE_FIRST_SECTION(pNt);
    for (GEU32 i = 0; i < pNt->FileHeader.NumberOfSections; i++, pSec++)
        if (std::memcmp(pSec->Name, ".text", 5) == 0)
        {
            a_Image.pText = pBase + pSec->VirtualAddress;
            a_Image.uTextSize = pSec->Misc.VirtualSize;
        }
    return a_Image.pText != nullptr;
}

GEBool IsReadable(GEU8 const *a_p)
{
    MEMORY_BASIC_INFORMATION mbi;
    if (!::VirtualQuery(a_p, &mbi, sizeof(mbi)) || mbi.State != MEM_COMMIT)
        return GEFalse;
    return (mbi.Protect & (PAGE_READONLY | PAGE_READWRITE | PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE |
                           PAGE_WRITECOPY | PAGE_EXECUTE_WRITECOPY)) != 0 &&
           (mbi.Protect & PAGE_GUARD) == 0;
}

// Address of a zero-terminated ASCII string inside the image (readable pages only).
GEU8 const *FindString(SImage const &a_Image, char const *a_str)
{
    size_t uLen = std::strlen(a_str) + 1;
    GEU8 const *p = a_Image.pAll;
    GEU8 const *pEnd = a_Image.pAll + a_Image.uSize;
    while (p < pEnd)
    {
        MEMORY_BASIC_INFORMATION mbi;
        if (!::VirtualQuery(p, &mbi, sizeof(mbi)))
            break;
        GEU8 const *pRegionEnd = static_cast<GEU8 const *>(mbi.BaseAddress) + mbi.RegionSize;
        if (pRegionEnd > pEnd)
            pRegionEnd = pEnd;
        if (IsReadable(p))
            for (GEU8 const *q = p; q + uLen <= pRegionEnd; q++)
                if (*q == static_cast<GEU8>(a_str[0]) && std::memcmp(q, a_str, uLen) == 0)
                    return q;
        p = pRegionEnd;
    }
    return nullptr;
}

GEBool FindLoadGame()
{
    SImage img;
    if (!GetImage("Game.dll", img))
    {
        Log("find: Game.dll not loaded");
        return GEFalse;
    }
    GEU8 const *pStr = FindString(img, "gCHUDFileManager::LoadGame -> Main menu is not attached.");
    if (!pStr)
    {
        Log("find: LoadGame message string not found in Game.dll");
        return GEFalse;
    }
    autoload::SCode Code;
    Code.pText = img.pText;
    Code.uSize = img.uTextSize;
    Code.uVa = reinterpret_cast<GEU32>(img.pText);
    autoload::SFound Found;
    autoload::EFind eResult = autoload::FindLoadGame(Code, reinterpret_cast<GEU32>(pStr), Found, [&](GEU32 i) {
        Log("find: call of LoadGame at %p is not 'call; push eax; call' - skipped", img.pText + i);
    });
    switch (eResult)
    {
    case autoload::Find_PushedTwice:
        Log("find: LoadGame message string is pushed more than once - unknown Game.dll, disabled");
        return GEFalse;
    case autoload::Find_NoPush: Log("find: nobody pushes the LoadGame message string"); return GEFalse;
    case autoload::Find_NoFunctionStart: Log("find: start of LoadGame not found"); return GEFalse;
    case autoload::Find_DifferentGetters:
        Log("find: callers of LoadGame use different getters (%08X, %08X) - disabled", Found.uGetter,
            Found.uOtherGetter);
        return GEFalse;
    case autoload::Find_NoGetter:
        Log("find: file manager getter not found (%d calls of LoadGame)", Found.iCalls);
        return GEFalse;
    default: break;
    }
    GEU8 const *pFunc = img.pText + Found.uFunc;
    GEU8 const *pGetter = reinterpret_cast<GEU8 const *>(Found.uGetter);
    g_pLoadGame = reinterpret_cast<FLoadGame>(const_cast<GEU8 *>(pFunc));
    g_pGetFileManager = reinterpret_cast<FGetFileManager>(const_cast<GEU8 *>(pGetter));
    Log("find: LoadGame = Game.dll+0x%X, file manager getter = Game.dll+0x%X (%d callers)",
        static_cast<unsigned>(pFunc - img.pBase), static_cast<unsigned>(pGetter - img.pBase), Found.iCalls);
    return GETrue;
}

// --- choosing the save ---------------------------------------------------------------------------------------

// Folders that may hold saves. 1.0.0 trusted gCGameApp::GetSaveGameFolder(), but in this build it returns
// "Save" (game folder\Save, empty) while the game really saves to Documents\gothic3. So all candidates are searched.
GEInt SaveFolders(char (*a_arrOut)[MAX_PATH], GEInt a_iMax)
{
    GEInt n = 0;
    char strDocs[MAX_PATH];
    if (n < a_iMax && SUCCEEDED(::SHGetFolderPathA(nullptr, CSIDL_PERSONAL, nullptr, 0, strDocs)))
        std::snprintf(a_arrOut[n++], MAX_PATH, "%s\\gothic3", strDocs);
    char strApp[MAX_PATH] = "";
    __try
    {
        gCGameApp &App = static_cast<gCGameApp &>(eCApplication::GetInstance());
        GELPCChar p = App.GetSaveGameFolder().GetText();
        if (p && *p)
            ::GetFullPathNameA(p, MAX_PATH, strApp, nullptr);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        strApp[0] = 0;
    }
    if (strApp[0] && n < a_iMax && (n == 0 || _stricmp(strApp, a_arrOut[0]) != 0))
        lstrcpynA(a_arrOut[n++], strApp, MAX_PATH);
    return n;
}

// Newest save header file (*.g3sav*, not the *dat data part) -> its base name.
GEBool FindLatestSave(char *a_strName, size_t a_uSize)
{
    char arrFolders[2][MAX_PATH];
    GEInt iFolders = SaveFolders(arrFolders, 2);
    FILETIME ftBest = {};
    GEBool bFound = GEFalse;
    char const *strBestFolder = "";
    for (GEInt f = 0; f < iFolders; f++)
    {
        char strMask[MAX_PATH];
        std::snprintf(strMask, MAX_PATH, "%s\\*.g3sav*", arrFolders[f]);
        WIN32_FIND_DATAA fd;
        HANDLE h = ::FindFirstFileA(strMask, &fd);
        if (h == INVALID_HANDLE_VALUE)
        {
            Log("save: no saves in %s", arrFolders[f]);
            continue;
        }
        do
        {
            if (!autoload::IsSaveHeader(fd.cFileName, (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0))
                continue;
            if (!bFound || ::CompareFileTime(&fd.ftLastWriteTime, &ftBest) > 0)
            {
                ftBest = fd.ftLastWriteTime;
                lstrcpynA(a_strName, fd.cFileName, static_cast<int>(a_uSize));
                strBestFolder = arrFolders[f];
                bFound = GETrue;
            }
        } while (::FindNextFileA(h, &fd));
        ::FindClose(h);
    }
    if (!bFound)
    {
        Log("save: no save headers found");
        return GEFalse;
    }
    autoload::StripExtension(a_strName);
    Log("save: newest is '%s' in %s", a_strName, strBestFolder);
    return GETrue;
}

// --- the per-frame check -------------------------------------------------------------------------------------

GEBool IsMenuAttached(GELPVoid &a_pFileManager)
{
    __try
    {
        a_pFileManager = g_pGetFileManager();
        return a_pFileManager && *reinterpret_cast<GELPVoid *>(static_cast<GEU8 *>(a_pFileManager) + 4) != nullptr;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return GEFalse;
    }
}

GEBool IsGameRunningSafe()
{
    __try
    {
        return gCSession::GetSession().IsGameRunning();
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return GEFalse;
    }
}

GEBool CallLoadGame(GELPVoid a_pFileManager, bCString const &a_strName, DWORD &a_uException)
{
    a_uException = 0;
    __try
    {
        return g_pLoadGame(a_pFileManager, &a_strName);
    }
    __except (a_uException = GetExceptionCode(), EXCEPTION_EXECUTE_HANDLER)
    {
        return GEFalse;
    }
}

// LoadGame refuses before it changes anything (menu not attached, no world, no header, world not found), so a
// FALSE result may be retried: the menu can be attached from frame 1 while the world is not ready yet.
void DoLoad(GELPVoid a_pFileManager)
{
    g_State.bDone = true;
    if (g_State.iAttempts == 0 && (::GetAsyncKeyState(g_iBypassKey) & 0x8000))
    {
        Log("bypass key held - main menu stays");
        return;
    }
    char strName[MAX_PATH];
    if (_stricmp(g_strSave, "Latest") == 0)
    {
        if (!FindLatestSave(strName, sizeof(strName)))
            return;
    }
    else
        lstrcpynA(strName, g_strSave, sizeof(strName));

    g_State.iAttempts++;
    Log("loading '%s' (frame %u, attempt %d/%d)...", strName, g_State.uFrame, g_State.iAttempts,
        autoload::MaxAttempts);
    bCString strSave(strName);
    DWORD uException;
    DWORD uStart = ::GetTickCount();
    GEBool bOk = CallLoadGame(a_pFileManager, strSave, uException);
    if (uException)
        Log("LoadGame crashed with exception 0x%08lX", uException);
    else
        Log("LoadGame('%s') -> %s in %lu ms%s", strName, bOk ? "ok" : "FAILED", ::GetTickCount() - uStart,
            bOk ? "" : " (see Documents\\gothic3\\ge3log*.log for the reason)");
    if (autoload::ScheduleRetry(g_State, bOk != GEFalse, uException != 0))
        Log("will retry in %d frames", autoload::RetryFrames);
}

mCFunctionHook Hook_Process;
void GE_STDCALL Process(eCApplication *a_pThis)
{
    Hook_Process.GetOriginalFunction(&Process)(a_pThis);
    if (g_State.bDone)
        return;
    if (g_State.uFrame == 0)
        Log("first frame");

    GELPVoid pFileManager = nullptr;
    bool bAttached = IsMenuAttached(pFileManager) != GEFalse;
    autoload::SStep Step = autoload::Step(g_State, bAttached, g_iDelayFrames, [] {
        Log("main menu attached (frame %u)", g_State.uFrame);
        return IsGameRunningSafe() != GEFalse;
    });
    if (Step.iDetachedAfter)
        Log("main menu detached again after %d frames", Step.iDetachedAfter);
    if (Step.bGaveUp)
        Log("no main menu in 100000 frames - giving up");
    if (Step.bAlreadyRunning)
        Log("a game is already running - nothing to do");
    if (Step.bLoad)
        DoLoad(pFileManager);
}

// --- install -------------------------------------------------------------------------------------------------

void ReadSettings()
{
    char strPath[MAX_PATH];
    if (!::GetFullPathNameA("Ini\\AutoLoad.ini", MAX_PATH, strPath, nullptr))
        return;
    if (::GetFileAttributesA(strPath) == INVALID_FILE_ATTRIBUTES)
        Log("settings: %s not found, using defaults", strPath);
    char strValue[MAX_PATH];
    ::GetPrivateProfileStringA("Main", "Enabled", "true", strValue, sizeof(strValue), strPath);
    g_bEnabled = autoload::ParseEnabled(strValue);
    ::GetPrivateProfileStringA("Main", "Save", "Latest", g_strSave, sizeof(g_strSave), strPath);
    if (!g_strSave[0])
        lstrcpynA(g_strSave, "Latest", sizeof(g_strSave));
    g_iDelayFrames = static_cast<GEInt>(::GetPrivateProfileIntA("Main", "DelayFrames", 30, strPath));
    g_iDelayFrames = autoload::ClampDelayFrames(g_iDelayFrames);
    ::GetPrivateProfileStringA("Main", "BypassKey", "Shift", strValue, sizeof(strValue), strPath);
    g_iBypassKey = autoload::ParseBypassKey(strValue);
    Log("settings: Enabled=%d Save=%s DelayFrames=%d BypassKey=%s", static_cast<GEInt>(g_bEnabled), g_strSave,
        g_iDelayFrames, g_iBypassKey == VK_CONTROL ? "Ctrl" : g_iBypassKey == VK_MENU ? "Alt" : "Shift");
}

void Install()
{
    ReadSettings();
    if (!g_bEnabled)
    {
        Log("install: Enabled=false - nothing hooked");
        return;
    }
    if (!FindLoadGame())
    {
        Log("install: FAILED - mod disabled");
        return;
    }
    GELPVoid pProcess = PROC_Engine("?Process@eCApplication@@QAEXXZ");
    if (!pProcess)
    {
        Log("install: export eCApplication::Process not found - mod disabled");
        return;
    }
    if (!Hook_Process.Prepare(pProcess, &Process).ThisCall().Hook())
    {
        Log("install: hook eCApplication::Process FAILED - mod disabled");
        return;
    }
    Log("install: ok");
}

} // namespace

extern "C" __declspec(dllexport) gSScriptInit const *GE_STDCALL ScriptInit(void)
{
    g_pLog = std::fopen("AutoLoad.log", "w");
    Log("Script_AutoLoad " DAL_VERSION_STRING);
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
