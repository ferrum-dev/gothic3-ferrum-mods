// Script_ItemMapDiag.dll - diagnostic-only Gothic 3 script DLL. It changes NO game behaviour and writes no file but
// ItemMapDiag.log. One exception (1.3, "cp-hook", InstallInsHook): a 7-byte jump in memory at GUI.dll+52E6C, the
// Community Patch insertion that ItemMapCPFix also patches. The observer only counts and then runs the original
// bytes. Do not install it together with ItemMapCPFix: both compare the bytes first, so the one loaded second
// refuses to patch (ItemMapCPFix would then be off). Otherwise: no hooks, no writes into the game or other mods.
//
// Why: Script_ItemMap.dll 1.9 (U map) runs inside a hook of GFC CFFGFCWnd::OnPaint wrapped in __try/__except.
//   - an exception in its own code increments a counter (Script_ItemMap+0x69610); on the 3rd one it sets the
//     "disabled" flag (Script_ItemMap+0x695D9 = 1);
//   - an exception inside the original OnPaint call (GFC and every mod that hooked OnPaint before ItemMap) sets the
//     flag at once.
//   The flag is cleared only in ItemMap's ScriptInit (game start), so U does nothing until a restart.
//
// What this DLL logs:
//   1. Every first-chance exception (vectored handler, sees exceptions before any __except swallows them):
//      code, address as module+RVA, thread, the frame chain and return addresses found on the stack.
//      The first 5 of each (code, address) pair are logged in full, later ones are only counted (summary every 60 s).
//   2. Changes of ItemMap's state: disabled flag, own-exception counter, map open, enabled. When the flag or the
//      counter changes, the exceptions of the last 3 seconds are dumped in full ("!!!" lines).
//   3. Each press of the ItemMap hotkey (in the game window): ItemMap's flags and every condition that makes
//      ItemMap ignore the key (pause, menu, GUI page, dialog, console, ScriptsMenu).
//   4. Once, 15 s after start: the order in which script DLLs were loaded, and where GFC OnPaint jumps to.
// The vectored handler only copies raw numbers into a ring buffer (no locks, no allocation); a separate thread
// resolves module names and writes the log.

#include <g3sdk/Game.h>
#include <g3sdk/Script.h>

#include <tlhelp32.h>

#include <cstdarg>
#include <cstdio>
#include <cstring>

namespace
{

// --- log -------------------------------------------------------------------------------------------------------

FILE *g_pLog = nullptr;
long g_lLogBytes = 0;
constexpr long LOG_DETAIL_LIMIT = 20 * 1024 * 1024; // after 20 MB only "!!!" events and summaries are written

void LogV(GEBool a_bForce, char const *a_strFormat, va_list a_Args)
{
    if (!g_pLog || (!a_bForce && g_lLogBytes > LOG_DETAIL_LIMIT))
        return;
    SYSTEMTIME t;
    ::GetLocalTime(&t);
    int n = std::fprintf(g_pLog, "%02d:%02d:%02d.%03d  ", t.wHour, t.wMinute, t.wSecond, t.wMilliseconds);
    n += std::vfprintf(g_pLog, a_strFormat, a_Args);
    std::fputc('\n', g_pLog);
    std::fflush(g_pLog);
    if (n > 0)
        g_lLogBytes += n + 1;
}

void Log(char const *a_strFormat, ...)
{
    va_list args;
    va_start(args, a_strFormat);
    LogV(GEFalse, a_strFormat, args);
    va_end(args);
}

void LogImportant(char const *a_strFormat, ...)
{
    va_list args;
    va_start(args, a_strFormat);
    LogV(GETrue, a_strFormat, args);
    va_end(args);
}

// --- ring buffer filled by the vectored exception handler ------------------------------------------------------

constexpr int RING_SIZE = 128;
constexpr int MAX_FRAMES = 16;
constexpr int MAX_STACK = 64;

struct SException
{
    volatile LONG lSeq; // 0 = being written, otherwise sequence number (1, 2, ...)
    DWORD uTick;
    DWORD uThread;
    DWORD uCode;
    DWORD uAddress;
    DWORD uFlags;
    DWORD uParamCount;
    DWORD arrParams[2];
    DWORD uEsp, uEbp, uEdx;
    DWORD uStackLow, uStackHigh;
    // 1.2: the CP GUI.dll insertion (GUI+52E6C) tests word [ebp+64h] == 0DC87h. Keep [ebp+40h..ebp+7Ch] to see
    // what the caller had in that slot when the test passed by accident.
    DWORD uEbpWin; // number of valid dwords in arrEbpWin
    DWORD arrEbpWin[16];
    DWORD uFrameCount;
    DWORD arrFrames[MAX_FRAMES]; // return addresses from the EBP chain
    DWORD uStackCount;
    DWORD arrStack[MAX_STACK]; // raw stack dwords from ESP
};

SException g_arrRing[RING_SIZE];
volatile LONG g_lNextSeq = 0;

volatile DWORD g_uProbeThread = 0; // 1.3: VectoredHandler ignores exceptions of this thread while it probes memory

LONG CALLBACK VectoredHandler(PEXCEPTION_POINTERS a_pInfo)
{
    EXCEPTION_RECORD const *pRec = a_pInfo->ExceptionRecord;
    CONTEXT const *pCtx = a_pInfo->ContextRecord;
    DWORD uCode = pRec->ExceptionCode;
    // Informational codes (thread naming 0x406D1388, OutputDebugString 0x40010006, ...) are not errors.
    if (uCode < 0x80000000u)
        return EXCEPTION_CONTINUE_SEARCH;
    // 1.3: our own guarded memory probes (OnInsMatch) are not interesting.
    if (g_uProbeThread && g_uProbeThread == ::GetCurrentThreadId())
        return EXCEPTION_CONTINUE_SEARCH;

    LONG lSeq = ::InterlockedIncrement(&g_lNextSeq);
    SException &e = g_arrRing[lSeq % RING_SIZE];
    e.lSeq = 0;
    e.uTick = ::GetTickCount();
    e.uThread = ::GetCurrentThreadId();
    e.uCode = uCode;
    e.uAddress = reinterpret_cast<DWORD>(pRec->ExceptionAddress);
    e.uFlags = pRec->ExceptionFlags;
    e.uParamCount = pRec->NumberParameters;
    e.arrParams[0] = pRec->NumberParameters > 0 ? static_cast<DWORD>(pRec->ExceptionInformation[0]) : 0;
    e.arrParams[1] = pRec->NumberParameters > 1 ? static_cast<DWORD>(pRec->ExceptionInformation[1]) : 0;
    e.uEsp = pCtx->Esp;
    e.uEbp = pCtx->Ebp;

    // Only memory inside this thread's stack is read, so the handler itself cannot fault.
    NT_TIB const *pTib = reinterpret_cast<NT_TIB const *>(::NtCurrentTeb());
    DWORD uLow = reinterpret_cast<DWORD>(pTib->StackLimit);
    DWORD uHigh = reinterpret_cast<DWORD>(pTib->StackBase);
    e.uEdx = pCtx->Edx;
    e.uStackLow = uLow;
    e.uStackHigh = uHigh;

    DWORD n = 0;
    DWORD uWin = pCtx->Ebp + 0x40;
    if (pCtx->Ebp >= uLow && uWin + sizeof(e.arrEbpWin) <= uHigh && (uWin & 3) == 0)
        for (; n < 16; n++)
            e.arrEbpWin[n] = reinterpret_cast<DWORD const *>(uWin)[n];
    e.uEbpWin = n;

    n = 0;
    DWORD uFrame = pCtx->Ebp;
    while (n < MAX_FRAMES && uFrame >= uLow && uFrame + 8 <= uHigh && (uFrame & 3) == 0)
    {
        DWORD const *p = reinterpret_cast<DWORD const *>(uFrame);
        e.arrFrames[n++] = p[1];
        if (p[0] <= uFrame)
            break;
        uFrame = p[0];
    }
    e.uFrameCount = n;

    n = 0;
    DWORD uSp = pCtx->Esp;
    if (uSp >= uLow && uSp < uHigh && (uSp & 3) == 0)
        for (DWORD const *p = reinterpret_cast<DWORD const *>(uSp);
             n < MAX_STACK && reinterpret_cast<DWORD>(p + 1) <= uHigh; p++)
            e.arrStack[n++] = *p;
    e.uStackCount = n;

    ::InterlockedExchange(&e.lSeq, lSeq);
    return EXCEPTION_CONTINUE_SEARCH; // never handles anything
}

// --- module helpers (logger thread only) -----------------------------------------------------------------------

char const *ModuleOf(DWORD a_uAddress, char *a_strBuffer, size_t a_uSize)
{
    HMODULE hModule = nullptr;
    if (::GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                             reinterpret_cast<LPCSTR>(a_uAddress), &hModule) &&
        hModule)
    {
        char strPath[MAX_PATH];
        if (::GetModuleFileNameA(hModule, strPath, MAX_PATH))
        {
            char const *p = std::strrchr(strPath, '\\');
            std::snprintf(a_strBuffer, a_uSize, "%s+%05X", p ? p + 1 : strPath,
                          a_uAddress - reinterpret_cast<DWORD>(hModule));
            return a_strBuffer;
        }
    }
    std::snprintf(a_strBuffer, a_uSize, "%08X(no module)", a_uAddress);
    return a_strBuffer;
}

GEBool InModule(DWORD a_uAddress)
{
    HMODULE hModule = nullptr;
    return ::GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                                reinterpret_cast<LPCSTR>(a_uAddress), &hModule) &&
           hModule;
}

GEBool ReadBytes(DWORD a_uAddress, void *a_pOut, size_t a_uSize)
{
    __try
    {
        std::memcpy(a_pOut, reinterpret_cast<void const *>(a_uAddress), a_uSize);
        return GETrue;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return GEFalse;
    }
}

// Heuristic: a stack value is a return address if it points into a module and is preceded by a call instruction.
GEBool LooksLikeReturnAddress(DWORD a_uValue)
{
    if (a_uValue < 0x10000 || !InModule(a_uValue))
        return GEFalse;
    GEU8 b[7];
    if (!ReadBytes(a_uValue - 7, b, sizeof(b)))
        return GEFalse;
    return b[2] == 0xE8 /* call rel32 */ || b[5] == 0xFF /* call reg */ || b[4] == 0xFF /* call [reg+d8] */ ||
           b[1] == 0xFF /* call [mem]/[reg+d32] */;
}

char const *CodeName(DWORD a_uCode)
{
    switch (a_uCode)
    {
    case 0xC0000005: return "ACCESS_VIOLATION";
    case 0xC000001D: return "ILLEGAL_INSTRUCTION";
    case 0xC0000094: return "INT_DIVIDE_BY_ZERO";
    case 0xC00000FD: return "STACK_OVERFLOW";
    case 0xC0000409: return "STACK_BUFFER_OVERRUN";
    case 0xC000008E: return "FLT_DIVIDE_BY_ZERO";
    case 0xC0000090: return "FLT_INVALID_OPERATION";
    case 0xE06D7363: return "C++ throw";
    case 0x80000003: return "BREAKPOINT";
    case 0x80000004: return "SINGLE_STEP";
    default: return "";
    }
}

void LogException(SException const &e, GEBool a_bImportant, char const *a_strPrefix)
{
    void (*pLog)(char const *, ...) = a_bImportant ? &LogImportant : &Log;
    char strWhere[128], strTmp[128];
    char strExtra[96] = "";
    if (e.uCode == 0xC0000005 && e.uParamCount >= 2)
        std::snprintf(strExtra, sizeof(strExtra), " (%s %08X)",
                      e.arrParams[0] == 0 ? "read" : e.arrParams[0] == 1 ? "write" : "execute", e.arrParams[1]);
    pLog("%sexception #%ld %08X %s%s at %s, thread %lu, %lu ms ago", a_strPrefix, e.lSeq, e.uCode,
         CodeName(e.uCode), strExtra, ModuleOf(e.uAddress, strWhere, sizeof(strWhere)), e.uThread,
         ::GetTickCount() - e.uTick);

    char strLine[1024];
    size_t uLen = 0;
    strLine[0] = 0;
    for (DWORD i = 0; i < e.uFrameCount && uLen < sizeof(strLine) - 140; i++)
        uLen += std::snprintf(strLine + uLen, sizeof(strLine) - uLen, " %s", ModuleOf(e.arrFrames[i], strTmp, sizeof(strTmp)));
    pLog("%s   frames:%s", a_strPrefix, e.uFrameCount ? strLine : " (none)");

    uLen = 0;
    strLine[0] = 0;
    int iFound = 0;
    for (DWORD i = 0; i < e.uStackCount && iFound < 14 && uLen < sizeof(strLine) - 140; i++)
        if (LooksLikeReturnAddress(e.arrStack[i]))
        {
            uLen += std::snprintf(strLine + uLen, sizeof(strLine) - uLen, " %s",
                                  ModuleOf(e.arrStack[i], strTmp, sizeof(strTmp)));
            iFound++;
        }
    pLog("%s   stack:%s", a_strPrefix, iFound ? strLine : " (none)");

    // 1.2: the slot the CP insertion tests, with an interpretation, plus its neighbourhood.
    if (e.uEbpWin == 16)
    {
        DWORD v = e.arrEbpWin[9]; // ebp+64h
        float f;
        std::memcpy(&f, &v, sizeof(f));
        char const *strKind = (v >= e.uStackLow && v < e.uStackHigh) ? "points into this stack"
                              : InModule(v)                          ? ModuleOf(v, strTmp, sizeof(strTmp))
                                                                     : "not stack/module";
        pLog("%s   slot: ebp=%08X esp=%08X edx=%08X [ebp+64h]=%08X (as float %g, as int %ld; %s)", a_strPrefix,
             e.uEbp, e.uEsp, e.uEdx, v, static_cast<double>(f), static_cast<long>(v), strKind);
        uLen = 0;
        strLine[0] = 0;
        for (DWORD i = 0; i < 16; i++)
            uLen += std::snprintf(strLine + uLen, sizeof(strLine) - uLen, " %s%08X", i == 9 ? "*" : "", e.arrEbpWin[i]);
        pLog("%s   ebp+40h..7Ch:%s", a_strPrefix, strLine);
    }
}

// --- dedupe / counting -----------------------------------------------------------------------------------------

struct SCount
{
    DWORD uCode, uAddress;
    long lCount, lReported;
};
constexpr int MAX_KEYS = 512;
SCount g_arrCounts[MAX_KEYS];
int g_iKeyCount = 0;
long g_lOverflowCount = 0;

SCount *CountFor(DWORD a_uCode, DWORD a_uAddress)
{
    for (int i = 0; i < g_iKeyCount; i++)
        if (g_arrCounts[i].uCode == a_uCode && g_arrCounts[i].uAddress == a_uAddress)
            return &g_arrCounts[i];
    if (g_iKeyCount >= MAX_KEYS)
        return nullptr;
    SCount &c = g_arrCounts[g_iKeyCount++];
    c.uCode = a_uCode;
    c.uAddress = a_uAddress;
    c.lCount = c.lReported = 0;
    return &c;
}

void LogSummary(GEBool a_bImportant)
{
    void (*pLog)(char const *, ...) = a_bImportant ? &LogImportant : &Log;
    GEBool bAny = GEFalse;
    for (int i = 0; i < g_iKeyCount; i++)
    {
        SCount &c = g_arrCounts[i];
        if (c.lCount == c.lReported)
            continue;
        if (!bAny)
            pLog("summary: exception counts since start (only changed ones)");
        bAny = GETrue;
        char strWhere[128];
        pLog("summary:   %6ld x %08X %s at %s", c.lCount, c.uCode, CodeName(c.uCode),
             ModuleOf(c.uAddress, strWhere, sizeof(strWhere)));
        c.lReported = c.lCount;
    }
    if (g_lOverflowCount)
        pLog("summary:   %ld exceptions with more than %d different addresses not counted", g_lOverflowCount, MAX_KEYS);
}

LONG g_lProcessedSeq = 0;

void ProcessRing()
{
    LONG lLast = g_lNextSeq;
    if (lLast - g_lProcessedSeq > RING_SIZE)
    {
        Log("note: %ld exceptions were overwritten before they could be read", lLast - g_lProcessedSeq - RING_SIZE);
        g_lProcessedSeq = lLast - RING_SIZE;
    }
    while (g_lProcessedSeq < lLast)
    {
        LONG lSeq = g_lProcessedSeq + 1;
        SException e = g_arrRing[lSeq % RING_SIZE];
        if (e.lSeq != lSeq)
        {
            if (e.lSeq == 0)
                break; // still being written, next round
            g_lProcessedSeq = lSeq; // overwritten
            continue;
        }
        g_lProcessedSeq = lSeq;
        SCount *pCount = CountFor(e.uCode, e.uAddress);
        if (!pCount)
        {
            g_lOverflowCount++;
            continue;
        }
        if (++pCount->lCount <= 5)
        {
            LogException(e, GEFalse, "");
            pCount->lReported = pCount->lCount;
        }
    }
}

void DumpRecent(DWORD a_uWindowMs)
{
    DWORD uNow = ::GetTickCount();
    LONG lLast = g_lNextSeq;
    int iDumped = 0;
    for (LONG lSeq = lLast > RING_SIZE ? lLast - RING_SIZE + 1 : 1; lSeq <= lLast; lSeq++)
    {
        SException e = g_arrRing[lSeq % RING_SIZE];
        if (e.lSeq != lSeq || uNow - e.uTick > a_uWindowMs)
            continue;
        LogException(e, GETrue, "!!!   ");
        iDumped++;
    }
    if (!iDumped)
        LogImportant("!!!   no exception in the last %lu ms", a_uWindowMs);
}

// --- ItemMap state ---------------------------------------------------------------------------------------------

DWORD g_uItemMap = 0;            // module base, 0 = unknown build / not loaded
constexpr DWORD RVA_DISABLED = 0x695D9;   // byte, 1 = plugin switched off until ScriptInit
constexpr DWORD RVA_OWN_EXC = 0x69610;    // int, own exceptions caught in OnPaint
constexpr DWORD RVA_MAP_OPEN = 0x695C6;   // byte, map shown
constexpr DWORD RVA_ENABLED = 0x67BA4;    // byte, set in ScriptInit, cleared in ScriptUnload
constexpr DWORD RVA_KEY_HELD = 0x695D5;   // byte, hotkey edge detection

struct SItemMapState
{
    GEBool bValid;
    GEU8 uDisabled, uMapOpen, uEnabled, uKeyHeld;
    GEInt iOwnExceptions;
};

SItemMapState ReadItemMap()
{
    SItemMapState s = {};
    if (!g_uItemMap)
        return s;
    s.bValid = ReadBytes(g_uItemMap + RVA_DISABLED, &s.uDisabled, 1) &&
               ReadBytes(g_uItemMap + RVA_OWN_EXC, &s.iOwnExceptions, 4) &&
               ReadBytes(g_uItemMap + RVA_MAP_OPEN, &s.uMapOpen, 1) &&
               ReadBytes(g_uItemMap + RVA_ENABLED, &s.uEnabled, 1) &&
               ReadBytes(g_uItemMap + RVA_KEY_HELD, &s.uKeyHeld, 1);
    return s;
}

// Checks that Script_ItemMap.dll is the analysed build (1.9, 435 200 bytes): the instructions that use the flag
// and the counter must reference exactly these addresses.
GEBool CheckItemMapBuild(DWORD a_uBase)
{
    GEU8 b1[7], b2[5];
    if (!ReadBytes(a_uBase + 0x5656, b1, 7) || !ReadBytes(a_uBase + 0x5646, b2, 5))
        return GEFalse;
    DWORD uFlag, uCounter;
    std::memcpy(&uFlag, b1 + 2, 4);
    std::memcpy(&uCounter, b2 + 1, 4);
    return b1[0] == 0xC6 && b1[1] == 0x05 && b1[6] == 0x01 && uFlag == a_uBase + RVA_DISABLED && b2[0] == 0xA1 &&
           uCounter == a_uBase + RVA_OWN_EXC;
}

// --- conditions that make ItemMap ignore the hotkey ------------------------------------------------------------

struct SGates
{
    int iPaused, iMenuOpen, iPageOpen, iDialog, iConsole, iScriptsMenu; // -1 = could not read
};

int ReadPaused()
{
    __try { return gCSession::GetSession().IsPaused() ? 1 : 0; }
    __except (EXCEPTION_EXECUTE_HANDLER) { return -1; }
}
int ReadMenuOpen()
{
    __try
    {
        gCGUIManager *p = gCSession::GetSession().GetGUIManager();
        return p ? (p->IsMenuOpen() ? 1 : 0) : -1;
    }
    __except (EXCEPTION_EXECUTE_HANDLER) { return -1; }
}
int ReadPageOpen()
{
    __try
    {
        gCGUIManager *p = gCSession::GetSession().GetGUIManager();
        return p ? (p->IsAnyPageOpen() ? 1 : 0) : -1;
    }
    __except (EXCEPTION_EXECUTE_HANDLER) { return -1; }
}
int ReadDialog()
{
    __try
    {
        gCInfoManager_PS *p = gCInfoManager_PS::GetInstance();
        return p ? (static_cast<GEBool>(p->IsRunning) ? 1 : 0) : 0;
    }
    __except (EXCEPTION_EXECUTE_HANDLER) { return -1; }
}
int ReadConsole()
{
    __try { return eCApplication::GetInstance().GetConsole().IsActive() ? 1 : 0; }
    __except (EXCEPTION_EXECUTE_HANDLER) { return -1; }
}
int ReadScriptsMenu()
{
    __try
    {
        HMODULE h = ::GetModuleHandleA("Script_ScriptsMenu.dll");
        if (!h)
            return 0;
        typedef bool(__cdecl * FIsMenuOpen)();
        FIsMenuOpen pfn = reinterpret_cast<FIsMenuOpen>(::GetProcAddress(h, "IsMenuOpen"));
        return pfn ? (pfn() ? 1 : 0) : -1;
    }
    __except (EXCEPTION_EXECUTE_HANDLER) { return -1; }
}

int g_iHotkey = 'U';

void ReadHotkey()
{
    char strPath[MAX_PATH], strValue[64];
    if (!::GetFullPathNameA("Ini\\ItemMap.ini", MAX_PATH, strPath, nullptr))
        return;
    ::GetPrivateProfileStringA("ItemMap", "ItemMapHotkey", "U", strValue, sizeof(strValue), strPath);
    char c = strValue[0];
    if (c >= 'a' && c <= 'z')
        c = static_cast<char>(c - 'a' + 'A');
    if (strValue[1] == 0 && ((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9')))
        g_iHotkey = c;
    else
        Log("hotkey: ItemMapHotkey='%s' is not a single letter/digit, watching U instead", strValue);
}

GEBool GameWindowInFront()
{
    DWORD uPid = 0;
    HWND h = ::GetForegroundWindow();
    return h && ::GetWindowThreadProcessId(h, &uPid) && uPid == ::GetCurrentProcessId();
}

void LogHotkeyPress()
{
    SItemMapState s = ReadItemMap();
    SGates g = {ReadPaused(), ReadMenuOpen(), ReadPageOpen(), ReadDialog(), ReadConsole(), ReadScriptsMenu()};
    char strItemMap[128] = "ItemMap state unknown";
    if (s.bValid)
        std::snprintf(strItemMap, sizeof(strItemMap), "disabled=%d ownExc=%d mapOpen=%d enabled=%d keyHeld=%d",
                      s.uDisabled, s.iOwnExceptions, s.uMapOpen, s.uEnabled, s.uKeyHeld);
    char const *strVerdict = "should work";
    if (s.bValid && s.uDisabled)
        strVerdict = "BLOCKED: ItemMap disabled itself (needs restart)";
    else if (s.bValid && !s.uEnabled)
        strVerdict = "BLOCKED: ItemMap not initialised";
    else if (!s.uMapOpen && g.iPaused == 1)
        strVerdict = "blocked: game paused";
    else if (g.iMenuOpen == 1 || g.iPageOpen == 1)
        strVerdict = "blocked: menu / GUI page open";
    else if (g.iDialog == 1)
        strVerdict = "blocked: dialog running";
    else if (g.iConsole == 1)
        strVerdict = "blocked: console active";
    else if (g.iScriptsMenu == 1)
        strVerdict = "blocked: ScriptsMenu open";
    LogImportant("key %c: %s | paused=%d menu=%d page=%d dialog=%d console=%d scriptsMenu=%d -> %s", g_iHotkey,
                 strItemMap, g.iPaused, g.iMenuOpen, g.iPageOpen, g.iDialog, g.iConsole, g.iScriptsMenu, strVerdict);
}

// --- one-time environment report -------------------------------------------------------------------------------

void LogEnvironment()
{
    LogImportant("env: modules in load order (scripts and engine):");
    HANDLE hSnap = ::CreateToolhelp32Snapshot(TH32CS_SNAPMODULE, 0);
    if (hSnap != INVALID_HANDLE_VALUE)
    {
        MODULEENTRY32 me = {};
        me.dwSize = sizeof(me);
        int i = 0;
        for (BOOL b = ::Module32First(hSnap, &me); b; b = ::Module32Next(hSnap, &me))
        {
            char const *n = me.szModule;
            if (_strnicmp(n, "Script", 6) == 0 || _stricmp(n, "Game.dll") == 0 || _stricmp(n, "Engine.dll") == 0 ||
                _stricmp(n, "GFC.dll") == 0 || _strnicmp(n, "paru", 4) == 0 || _stricmp(n, "d3d9.dll") == 0)
                LogImportant("env:   %3d %08X %s", i, reinterpret_cast<DWORD>(me.modBaseAddr), n);
            i++;
        }
        ::CloseHandle(hSnap);
    }
    HMODULE hGfc = ::GetModuleHandleA("GFC.dll");
    if (hGfc)
    {
        DWORD uPaint = reinterpret_cast<DWORD>(::GetProcAddress(hGfc, "?OnPaint@CFFGFCWnd@@UAEXXZ"));
        GEU8 b[5];
        char strWhere[128];
        if (uPaint && ReadBytes(uPaint, b, 5) && b[0] == 0xE9)
        {
            DWORD uDest = uPaint + 5 + *reinterpret_cast<GEI32 *>(b + 1);
            LogImportant("env: GFC OnPaint jumps to %s (last hook installed; hook stubs have no module)",
                         ModuleOf(uDest, strWhere, sizeof(strWhere)));
        }
    }
}

// --- 1.3: observe the CP insertion GUI+52E6C -------------------------------------------------------------------
// The CP 1.75 code at GUI.dll+52E6C (called from the text drawing function GUI+CFF0) decides who called it by
// `cmp word [ebp+64h],0DC87h`. ItemMap sometimes has a float there whose low 16 bits are DC87, and the insertion then
// reads garbage. To learn which caller the check is really meant for, the first 7 bytes of the insertion
// (pushad; xor ecx,ecx; mov edx,[esp+28h]) are replaced in memory by a jump to InsStub, which records the full
// value whenever the low 16 bits match and then runs exactly those 7 instructions and jumps back. The game's
// behaviour is unchanged; no file is modified.

DWORD g_uGui = 0;
DWORD g_uInsRet = 0; // GUI+52E73, the instruction after the replaced bytes
volatile LONG g_lInsCalls = 0;

struct SInsHit
{
    DWORD uValue;   // full [ebp+64h]
    DWORD uRet;     // [ebp+4]: who called GUI+CFF0
    volatile LONG lCount;
    volatile LONG lPass; // how often the insertion's second test (vtable low word 8494h) would pass too
    volatile LONG lLogged;
};
SInsHit g_arrIns[64];
volatile LONG g_lInsUsed = 0;
volatile LONG g_lInsLost = 0;

GEBool ProbeDword(DWORD a_uAddress, DWORD &a_uOut)
{
    MEMORY_BASIC_INFORMATION mbi;
    if (a_uAddress < 0x10000 || !::VirtualQuery(reinterpret_cast<LPCVOID>(a_uAddress), &mbi, sizeof(mbi)) ||
        mbi.State != MEM_COMMIT || (mbi.Protect & (PAGE_NOACCESS | PAGE_GUARD)) ||
        a_uAddress + 4 > reinterpret_cast<DWORD>(mbi.BaseAddress) + mbi.RegionSize)
        return GEFalse;
    return ReadBytes(a_uAddress, &a_uOut, 4);
}

void __stdcall OnInsMatch(DWORD a_uEbp, DWORD a_uEntryEsp)
{
    g_uProbeThread = ::GetCurrentThreadId();
    DWORD uValue = 0, uRet = 0, uArg = 0, uObj = 0, uVt = 0;
    ProbeDword(a_uEbp + 0x64, uValue);
    ProbeDword(a_uEbp + 4, uRet);
    // Same chain as the insertion: edx = [entry esp + 8]; edi = [edx-164h]; eax = [edi]; test ax == 8494h.
    LONG lPass = ProbeDword(a_uEntryEsp + 8, uArg) && ProbeDword(uArg - 0x164, uObj) && ProbeDword(uObj, uVt) &&
                 (uVt & 0xFFFF) == 0x8494;
    g_uProbeThread = 0;

    LONG n = g_lInsUsed;
    for (LONG i = 0; i < n; i++)
        if (g_arrIns[i].uValue == uValue && g_arrIns[i].uRet == uRet)
        {
            ::InterlockedIncrement(&g_arrIns[i].lCount);
            if (lPass)
                ::InterlockedIncrement(&g_arrIns[i].lPass);
            return;
        }
    if (n >= 64)
    {
        ::InterlockedIncrement(&g_lInsLost);
        return;
    }
    g_arrIns[n].uValue = uValue;
    g_arrIns[n].uRet = uRet;
    g_arrIns[n].lCount = 1;
    g_arrIns[n].lPass = lPass;
    g_arrIns[n].lLogged = 0;
    ::InterlockedExchange(&g_lInsUsed, n + 1);
}

__declspec(naked) void InsStub()
{
    __asm {
        lock inc dword ptr [g_lInsCalls]
        cmp word ptr [ebp+64h], 0DC87h
        jne orig
        pushad
        pushfd
        lea eax, [esp+24h]
        push eax
        push ebp
        call OnInsMatch
        popfd
        popad
    orig:
        pushad
        xor ecx, ecx
        mov edx, [esp+28h]
        jmp dword ptr [g_uInsRet]
    }
}

void InstallInsHook()
{
    HMODULE h = ::GetModuleHandleA("GUI.dll");
    if (!h)
    {
        LogImportant("cp-hook: GUI.dll not loaded - not hooking");
        return;
    }
    DWORD uBase = reinterpret_cast<DWORD>(h);
    GEU8 *p = reinterpret_cast<GEU8 *>(uBase + 0x52E6C);
    static GEU8 const s_arrExpected[] = {0x60, 0x31, 0xC9, 0x8B, 0x54, 0xE4, 0x28, 0x66,
                                         0x81, 0x7D, 0x64, 0x87, 0xDC, 0x74, 0x18};
    if (std::memcmp(p, s_arrExpected, sizeof(s_arrExpected)) != 0)
    {
        LogImportant("cp-hook: GUI.dll+52E6C has different bytes (other CP build?) - not hooking");
        return;
    }
    g_uGui = uBase;
    g_uInsRet = uBase + 0x52E73;
    DWORD uOld = 0;
    if (!::VirtualProtect(p, 7, PAGE_EXECUTE_READWRITE, &uOld))
    {
        LogImportant("cp-hook: VirtualProtect failed (%lu) - not hooking", ::GetLastError());
        return;
    }
    p[0] = 0xE9;
    DWORD uRel = reinterpret_cast<DWORD>(&InsStub) - (uBase + 0x52E6C + 5);
    std::memcpy(p + 1, &uRel, 4);
    p[5] = 0x90;
    p[6] = 0x90;
    ::VirtualProtect(p, 7, uOld, &uOld);
    ::FlushInstructionCache(::GetCurrentProcess(), p, 7);
    LogImportant("cp-hook: GUI.dll at %08X, insertion GUI+52E6C now jumps to the observer (behaviour unchanged)",
                 uBase);
}

void ReportInsHits(GEBool a_bSummary)
{
    char strA[128], strB[128];
    void (*pLogFn)(char const *, ...) = a_bSummary ? &Log : &LogImportant;
    LONG n = g_lInsUsed;
    for (LONG i = 0; i < n; i++)
    {
        SInsHit &e = g_arrIns[i];
        if (!e.lLogged || a_bSummary)
        {
            pLogFn("cp-check%s: [ebp+64h]=%08X (%s) caller of CFF0 %s | x%ld, vtable test passes x%ld",
                               a_bSummary ? " summary" : " NEW", e.uValue,
                               LooksLikeReturnAddress(e.uValue) ? ModuleOf(e.uValue, strA, sizeof(strA))
                                                                : "not a return address",
                               ModuleOf(e.uRet, strB, sizeof(strB)), e.lCount, e.lPass);
            e.lLogged = 1;
        }
    }
    if (a_bSummary)
        Log("cp-check summary: insertion called %ld times, distinct matches %ld, lost %ld", g_lInsCalls, n,
            g_lInsLost);
}

// --- logger thread ---------------------------------------------------------------------------------------------

volatile LONG g_lStop = 0;
PVOID g_pVeh = nullptr;
HANDLE g_hThread = nullptr;

DWORD WINAPI LoggerThread(LPVOID)
{
    DWORD uStart = ::GetTickCount();
    DWORD uLastSummary = uStart;
    GEBool bEnvDone = GEFalse;
    GEBool bKeyWasDown = GEFalse;
    SItemMapState prev = {};
    GEBool bHavePrev = GEFalse;

    while (!g_lStop)
    {
        ::Sleep(50);
        DWORD uNow = ::GetTickCount();

        if (!g_uItemMap)
        {
            HMODULE h = ::GetModuleHandleA("Script_ItemMap.dll");
            if (h)
            {
                if (CheckItemMapBuild(reinterpret_cast<DWORD>(h)))
                {
                    g_uItemMap = reinterpret_cast<DWORD>(h);
                    LogImportant("itemmap: Script_ItemMap.dll at %08X, build matches (1.9), watching its flags",
                                 g_uItemMap);
                }
                else
                {
                    static GEBool s_bWarned = GEFalse;
                    if (!s_bWarned)
                        LogImportant("itemmap: Script_ItemMap.dll is a different build - flag watch off, "
                                     "exceptions are still logged");
                    s_bWarned = GETrue;
                }
            }
        }

        ProcessRing();
        ReportInsHits(GEFalse);

        SItemMapState s = ReadItemMap();
        if (s.bValid)
        {
            if (!bHavePrev)
            {
                LogImportant("itemmap: start state disabled=%d ownExc=%d mapOpen=%d enabled=%d", s.uDisabled,
                             s.iOwnExceptions, s.uMapOpen, s.uEnabled);
            }
            else
            {
                if (s.uMapOpen != prev.uMapOpen)
                    Log("itemmap: map %s", s.uMapOpen ? "opened" : "closed");
                if (s.uEnabled != prev.uEnabled)
                    LogImportant("itemmap: enabled %d -> %d%s", prev.uEnabled, s.uEnabled,
                                 s.uEnabled ? "" : " (ScriptUnload: game is shutting down)");
                if (s.iOwnExceptions != prev.iOwnExceptions)
                {
                    LogImportant("!!! itemmap: own-exception counter %d -> %d (3 = switched off). Exceptions of the "
                                 "last 3 s:",
                                 prev.iOwnExceptions, s.iOwnExceptions);
                    DumpRecent(3000);
                }
                if (s.uDisabled != prev.uDisabled)
                {
                    LogImportant("!!! itemmap: DISABLED flag %d -> %d (ownExc=%d)%s. Exceptions of the last 3 s:",
                                 prev.uDisabled, s.uDisabled, s.iOwnExceptions,
                                 s.uEnabled ? "" : " - together with ScriptUnload, normal at exit");
                    DumpRecent(3000);
                    LogSummary(GETrue);
                }
            }
            prev = s;
            bHavePrev = GETrue;
        }

        GEBool bKeyDown = (::GetAsyncKeyState(g_iHotkey) & 0x8000) != 0;
        if (bKeyDown && !bKeyWasDown && GameWindowInFront())
            LogHotkeyPress();
        bKeyWasDown = bKeyDown;

        if (!bEnvDone && uNow - uStart > 15000)
        {
            LogEnvironment();
            bEnvDone = GETrue;
        }
        if (uNow - uLastSummary > 60000)
        {
            LogSummary(GEFalse);
            ReportInsHits(GETrue);
            uLastSummary = uNow;
        }
    }
    return 0;
}

void RemoveVeh()
{
    PVOID p = ::InterlockedExchangePointer(&g_pVeh, nullptr);
    if (p)
        ::RemoveVectoredExceptionHandler(p);
}

} // namespace

extern "C" __declspec(dllexport) gSScriptInit const *GE_STDCALL ScriptInit(void)
{
    g_pLog = std::fopen("ItemMapDiag.log", "w");
    LogImportant("Script_ItemMapDiag 1.3 - diagnostics for ItemMap (U map). Reads memory; additionally observes the "
                 "CP insertion GUI+52E6C through a jump in memory (game behaviour unchanged, no file modified).");
    // v1.0 crashed the game on exit: the script DLLs are unloaded while the handler/thread were still active.
    // Pin this DLL so its code stays mapped until the process ends, and clean up in ScriptUnload.
    HMODULE hSelf = nullptr;
    if (!::GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN,
                              reinterpret_cast<LPCSTR>(&ScriptInit), &hSelf))
        LogImportant("pin: GetModuleHandleEx(PIN) FAILED (%lu)", ::GetLastError());
    ReadHotkey();
    InstallInsHook();
    g_pVeh =::AddVectoredExceptionHandler(1, &VectoredHandler);
    if (g_pVeh)
        LogImportant("veh: vectored exception handler installed");
    else
        LogImportant("veh: AddVectoredExceptionHandler FAILED - exceptions will not be logged");
    g_hThread = ::CreateThread(nullptr, 0, &LoggerThread, nullptr, 0, nullptr);
    if (!g_hThread)
        LogImportant("thread: CreateThread FAILED - nothing more will be logged");
    static gSScriptInit s_ScriptInit;
    return &s_ScriptInit;
}

// Called by the script loader before the script DLLs are unloaded (game exit).
extern "C" __declspec(dllexport) void GE_STDCALL ScriptUnload(void)
{
    RemoveVeh();
    ::InterlockedExchange(&g_lStop, 1);
    if (g_hThread)
    {
        ::WaitForSingleObject(g_hThread, 2000);
        ::CloseHandle(g_hThread);
        g_hThread = nullptr;
    }
    LogImportant("unload: handler removed, logger stopped");
    if (g_pLog)
    {
        std::fclose(g_pLog);
        g_pLog = nullptr;
    }
}

BOOL APIENTRY DllMain(HMODULE hModule, DWORD dwReason, LPVOID)
{
    if (dwReason == DLL_PROCESS_ATTACH)
        ::DisableThreadLibraryCalls(hModule);
    else if (dwReason == DLL_PROCESS_DETACH)
        RemoveVeh(); // last resort if ScriptUnload was not called
    return TRUE;
}
