// Script_MemReserve 1.0.1
//
// Problem: after ~1 h of play the 32-bit address space of Gothic3.exe is fragmented. Loading a save re-reads the world
// layer SysDyn_{9A103CC2-...}.lrentdat (71 MB, Projects_compiled.m17) into one buffer: FileSystem.dll+1FDA calls
// bCMemoryAdmin::Malloc, which for blocks > 3FFF0h does HeapAlloc(GetProcessHeap()) (SharedBase+1FCFF), on failure
// HeapCompact + one retry, then gives up -> "FATAL ERROR ... Failed allocate buffer for file data" (ge3log: largest
// free block 3 MB, "allocs failed 26/26"). 24 of 34 crash logs 29.11-09.12.2026 were this.
//
// Fix: an emergency reserve. At start this DLL reserves (MEM_RESERVE, top-down, nothing committed) RESERVE_MB of
// address space while it is still in one piece. SharedBase.dll's imports of HeapAlloc and VirtualAlloc are redirected
// to wrappers: when a large request (>= 1 MB, new address) fails, the reserve is released and the request is
// repeated once - it then fits into the freed hole. A background thread takes the reserve again as soon as a free
// region of that size exists (for example after the load buffer has been freed). Only address space is reserved:
// no RAM is used. Every release / re-take is logged in MemReserve.log.

#include <g3sdk/Game.h>
#include <g3sdk/Script.h>

#include <cstdarg>
#include <cstdio>
#include <cstring>

namespace
{

FILE *g_pLog = nullptr;
CRITICAL_SECTION g_csLog;

void Log(char const *a_strFormat, ...)
{
    if (!g_pLog)
        return;
    ::EnterCriticalSection(&g_csLog);
    SYSTEMTIME t;
    ::GetLocalTime(&t);
    std::fprintf(g_pLog, "%02d:%02d:%02d.%03d  ", t.wHour, t.wMinute, t.wSecond, t.wMilliseconds);
    va_list args;
    va_start(args, a_strFormat);
    std::vfprintf(g_pLog, a_strFormat, args);
    va_end(args);
    std::fputc('\n', g_pLog);
    std::fflush(g_pLog);
    ::LeaveCriticalSection(&g_csLog);
}

} // namespace

#include "MemReserveLogic.h"

namespace
{

DWORD const RETAKE_INTERVAL_MS = 2000;

DWORD WINAPI RetakeThread(LPVOID)
{
    for (;;)
    {
        ::Sleep(RETAKE_INTERVAL_MS);
        if (!g_pReserve)
            TakeReserve("again, a large enough free region appeared");
    }
}

void Install()
{
    HMODULE hSharedBase = ::GetModuleHandleA("SharedBase.dll");
    if (!hSharedBase)
    {
        Log("SharedBase.dll not loaded - nothing changed");
        return;
    }
    SFree f = ScanFree();
    Log("address space at start: free %u MB, largest free block %u MB", static_cast<unsigned>(f.uTotal >> 20),
        static_cast<unsigned>(f.uLargest >> 20));
    if (!TakeReserve("at start"))
    {
        Log("could not reserve %u MB - nothing changed", static_cast<unsigned>(RESERVE_MB));
        return;
    }
    DWORD uPrevHeap = 0, uPrevVirtual = 0;
    // Take the originals (or whatever another mod put there) before the slots point to the hooks.
    DWORD *pHeapSlot = FindImport(hSharedBase, "KERNEL32.dll", "HeapAlloc");
    DWORD *pVirtualSlot = FindImport(hSharedBase, "KERNEL32.dll", "VirtualAlloc");
    g_pfnHeapAlloc = pHeapSlot ? reinterpret_cast<PFN_HeapAlloc>(*pHeapSlot) : nullptr;
    g_pfnVirtualAlloc = pVirtualSlot ? reinterpret_cast<PFN_VirtualAlloc>(*pVirtualSlot) : nullptr;
    bool bHeap = g_pfnHeapAlloc && Redirect(hSharedBase, "HeapAlloc", reinterpret_cast<void *>(&HeapAllocHook),
                                            uPrevHeap);
    bool bVirtual = g_pfnVirtualAlloc && Redirect(hSharedBase, "VirtualAlloc",
                                                  reinterpret_cast<void *>(&VirtualAllocHook), uPrevVirtual);
    Log("SharedBase.dll at %08X: HeapAlloc %s, VirtualAlloc %s", reinterpret_cast<DWORD>(hSharedBase),
        bHeap ? "redirected" : "NOT redirected", bVirtual ? "redirected" : "NOT redirected");
    HANDLE hThread = ::CreateThread(nullptr, 0, &RetakeThread, nullptr, 0, nullptr);
    if (hThread)
        ::CloseHandle(hThread);
    else
        Log("re-take thread not started (%lu) - the reserve is used only once", ::GetLastError());
}

} // namespace

extern "C" __declspec(dllexport) gSScriptInit const *GE_STDCALL ScriptInit(void)
{
    ::InitializeCriticalSection(&g_csLog);
    ::InitializeCriticalSection(&g_csReserve);
    g_pLog = std::fopen("MemReserve.log", "w");
    Log("Script_MemReserve 1.0.1 - keeps %u MB of address space for loads after long play",
        static_cast<unsigned>(RESERVE_MB));
    HMODULE hSelf = nullptr;
    if (!::GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN,
                              reinterpret_cast<LPCSTR>(&ScriptInit), &hSelf))
        Log("pin FAILED (%lu) - nothing changed, to avoid a crash at exit", ::GetLastError());
    else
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
