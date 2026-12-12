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
GEBool g_bDone = GEFalse;
GEU32 g_uFrame = 0;
GEInt g_iMenuFrames = 0;
GEU32 g_uNextTryFrame = 0; // after a refused LoadGame: wait until this frame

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

GEU8 const *CallTarget(GEU8 const *a_pCall)
{
    return a_pCall + 5 + *reinterpret_cast<GEI32 const *>(a_pCall + 1);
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
    // push imm32 of that string
    GEU8 const *pPush = nullptr;
    GEU32 uStr = reinterpret_cast<GEU32>(pStr);
    for (GEU32 i = 0; i + 5 <= img.uTextSize; i++)
        if (img.pText[i] == 0x68 && *reinterpret_cast<GEU32 const *>(img.pText + i + 1) == uStr)
        {
            if (pPush)
            {
                Log("find: LoadGame message string is pushed more than once - unknown Game.dll, disabled");
                return GEFalse;
            }
            pPush = img.pText + i;
        }
    if (!pPush)
    {
        Log("find: nobody pushes the LoadGame message string");
        return GEFalse;
    }
    // Function start: nearest "push ebp; mov ebp, esp" right after int3/nop padding, at most 0x100 bytes back.
    GEU8 const *pFunc = nullptr;
    for (GEU8 const *p = pPush; p > pPush - 0x100 && p > img.pText; p--)
        if (p[0] == 0x55 && p[1] == 0x8B && p[2] == 0xEC && (p[-1] == 0xCC || p[-1] == 0x90))
        {
            pFunc = p;
            break;
        }
    if (!pFunc)
    {
        Log("find: start of LoadGame not found");
        return GEFalse;
    }

    // Callers: "call GetFM; push eax; call LoadGame". All must name the same getter.
    GEU8 const *pGetter = nullptr;
    GEInt iCalls = 0;
    for (GEU32 i = 6; i + 5 <= img.uTextSize; i++)
    {
        GEU8 const *p = img.pText + i;
        if (p[0] != 0xE8 || CallTarget(p) != pFunc)
            continue;
        iCalls++;
        if (p[-1] != 0x50 || p[-6] != 0xE8)
        {
            Log("find: call of LoadGame at %p is not 'call; push eax; call' - skipped", p);
            continue;
        }
        GEU8 const *pThis = CallTarget(p - 6);
        if (pGetter && pGetter != pThis)
        {
            Log("find: callers of LoadGame use different getters (%p, %p) - disabled", pGetter, pThis);
            return GEFalse;
        }
        pGetter = pThis;
    }
    if (!pGetter)
    {
        Log("find: file manager getter not found (%d calls of LoadGame)", iCalls);
        return GEFalse;
    }
    g_pLoadGame = reinterpret_cast<FLoadGame>(const_cast<GEU8 *>(pFunc));
    g_pGetFileManager = reinterpret_cast<FGetFileManager>(const_cast<GEU8 *>(pGetter));
    Log("find: LoadGame = Game.dll+0x%X, file manager getter = Game.dll+0x%X (%d callers)",
        static_cast<unsigned>(pFunc - img.pBase), static_cast<unsigned>(pGetter - img.pBase), iCalls);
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

GEBool EndsWithI(char const *a_str, char const *a_strEnd)
{
    size_t n = std::strlen(a_str), m = std::strlen(a_strEnd);
    return n >= m && _stricmp(a_str + n - m, a_strEnd) == 0;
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
            if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
                continue;
            if (EndsWithI(fd.cFileName, "dat"))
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
    char *pDot = std::strrchr(a_strName, '.');
    if (pDot)
        *pDot = 0;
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
GEInt g_iAttempts = 0;
GEInt const MaxAttempts = 5;
GEInt const RetryFrames = 60;

void DoLoad(GELPVoid a_pFileManager)
{
    g_bDone = GETrue;
    if (g_iAttempts == 0 && (::GetAsyncKeyState(g_iBypassKey) & 0x8000))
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

    g_iAttempts++;
    Log("loading '%s' (frame %u, attempt %d/%d)...", strName, g_uFrame, g_iAttempts, MaxAttempts);
    bCString strSave(strName);
    DWORD uException;
    DWORD uStart = ::GetTickCount();
    GEBool bOk = CallLoadGame(a_pFileManager, strSave, uException);
    if (uException)
        Log("LoadGame crashed with exception 0x%08lX", uException);
    else
        Log("LoadGame('%s') -> %s in %lu ms%s", strName, bOk ? "ok" : "FAILED", ::GetTickCount() - uStart,
            bOk ? "" : " (see Documents\\gothic3\\ge3log*.log for the reason)");
    if (!bOk && !uException && g_iAttempts < MaxAttempts)
    {
        Log("will retry in %d frames", RetryFrames);
        g_bDone = GEFalse;
        g_uNextTryFrame = g_uFrame + RetryFrames;
    }
}

mCFunctionHook Hook_Process;
void GE_STDCALL Process(eCApplication *a_pThis)
{
    Hook_Process.GetOriginalFunction(&Process)(a_pThis);
    if (g_bDone)
        return;
    g_uFrame++;
    if (g_uFrame == 1)
        Log("first frame");

    GELPVoid pFileManager = nullptr;
    if (!IsMenuAttached(pFileManager))
    {
        if (g_iMenuFrames)
            Log("main menu detached again after %d frames", g_iMenuFrames);
        g_iMenuFrames = 0;
        if (g_uFrame > 100000)
        {
            Log("no main menu in 100000 frames - giving up");
            g_bDone = GETrue;
        }
        return;
    }
    if (g_iMenuFrames == 0)
    {
        Log("main menu attached (frame %u)", g_uFrame);
        if (IsGameRunningSafe())
        {
            Log("a game is already running - nothing to do");
            g_bDone = GETrue;
            return;
        }
    }
    if (++g_iMenuFrames < g_iDelayFrames || g_uFrame < g_uNextTryFrame)
        return;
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
    g_bEnabled = !(_stricmp(strValue, "false") == 0 || std::strcmp(strValue, "0") == 0 || _stricmp(strValue, "no") == 0);
    ::GetPrivateProfileStringA("Main", "Save", "Latest", g_strSave, sizeof(g_strSave), strPath);
    if (!g_strSave[0])
        lstrcpynA(g_strSave, "Latest", sizeof(g_strSave));
    g_iDelayFrames = static_cast<GEInt>(::GetPrivateProfileIntA("Main", "DelayFrames", 30, strPath));
    if (g_iDelayFrames < 1)
        g_iDelayFrames = 1;
    ::GetPrivateProfileStringA("Main", "BypassKey", "Shift", strValue, sizeof(strValue), strPath);
    if (_stricmp(strValue, "Ctrl") == 0 || _stricmp(strValue, "Control") == 0)
        g_iBypassKey = VK_CONTROL;
    else if (_stricmp(strValue, "Alt") == 0)
        g_iBypassKey = VK_MENU;
    else
        g_iBypassKey = VK_SHIFT;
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
