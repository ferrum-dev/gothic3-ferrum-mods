// Offline test for MemReserveLogic.h: the real reserve, the hooks over fake allocators, and the import redirect on
// this test's own import table. Exit code = number of failed checks. Run: ctest -C Release in build.

#include <windows.h>

#include <cstdio>

static void Log(char const *, ...)
{
}

#include "MemReserveLogic.h"

static int g_iFails = 0, g_iChecks = 0;

static void Check(bool a_bOk, char const *a_strWhat)
{
    ++g_iChecks;
    if (!a_bOk)
        ++g_iFails;
    std::printf("[%s] %s\n", a_bOk ? "PASS" : "FAIL", a_strWhat);
}

// Fake allocators: fail the first g_iFailFirst calls, then succeed.
static int g_iCalls = 0, g_iFailFirst = 0;
static DWORD g_uLastFlags = 0;
static int g_iDummy = 0;

static LPVOID Answer()
{
    return ++g_iCalls > g_iFailFirst ? &g_iDummy : nullptr;
}

static LPVOID WINAPI FakeHeapAlloc(HANDLE, DWORD a_uFlags, SIZE_T)
{
    g_uLastFlags = a_uFlags;
    return Answer();
}

static LPVOID WINAPI FakeVirtualAlloc(LPVOID, SIZE_T, DWORD, DWORD)
{
    return Answer();
}

static void Reset(int a_iFailFirst)
{
    g_iCalls = 0;
    g_iFailFirst = a_iFailFirst;
    g_lReleases = g_lRescued = g_lFailedAnyway = 0;
    TakeReserve("test");
}

static bool Untouched()
{
    return g_pReserve && g_iCalls == 1 && g_lReleases == 0;
}

static void TestReserve()
{
    Check(TakeReserve("test") && g_pReserve, "reserve: taken");
    MEMORY_BASIC_INFORMATION mbi;
    ::VirtualQuery(g_pReserve, &mbi, sizeof(mbi));
    Check(mbi.State == MEM_RESERVE && mbi.RegionSize >= RESERVE_SIZE, "reserve: 96 MB reserved, nothing committed");
    Check(!TakeReserve("test"), "reserve: not taken twice");
    Check(ReleaseReserveLocked() && !g_pReserve, "reserve: released");
    Check(!ReleaseReserveLocked(), "reserve: nothing to release the second time");
    SFree f = ScanFree();
    Check(f.uLargest >= RESERVE_SIZE && f.uTotal >= f.uLargest, "scan: sees the freed hole");
}

static void TestHeapHook()
{
    g_pfnHeapAlloc = &FakeHeapAlloc;
    HANDLE const h = ::GetProcessHeap();

    Reset(0);
    Check(HeapAllocHook(h, 0, LARGE_REQUEST) == &g_iDummy && Untouched(), "heap: success keeps the reserve");
    Reset(1);
    Check(!HeapAllocHook(h, 0, LARGE_REQUEST - 1) && Untouched(), "heap: small failure keeps the reserve");
    Reset(1);
    Check(HeapAllocHook(h, 0, LARGE_REQUEST) == &g_iDummy && !g_pReserve && g_iCalls == 2 && g_lRescued == 1,
          "heap: large failure releases and retries");
    Reset(99);
    Check(!HeapAllocHook(h, 0, LARGE_REQUEST) && g_iCalls == 2 && g_lFailedAnyway == 1, "heap: one retry only");
    Reset(99);
    ReleaseReserveLocked();
    Check(!HeapAllocHook(h, 0, LARGE_REQUEST) && g_iCalls == 1 && g_lReleases == 0,
          "heap: without a reserve no retry");
    Reset(99);
    HeapAllocHook(h, HEAP_GENERATE_EXCEPTIONS, 16);
    Check(g_iCalls == 2 && g_uLastFlags == HEAP_GENERATE_EXCEPTIONS,
          "heap: HEAP_GENERATE_EXCEPTIONS is restored for the last call");
}

static void TestVirtualHook()
{
    g_pfnVirtualAlloc = &FakeVirtualAlloc;
    // TakeReserve uses the real VirtualAlloc, so the fakes only see the hook's calls.
    Reset(0);
    Check(VirtualAllocHook(nullptr, LARGE_REQUEST, MEM_RESERVE, PAGE_READWRITE) == &g_iDummy && Untouched(),
          "virtual: success keeps the reserve");
    Reset(1);
    Check(VirtualAllocHook(nullptr, LARGE_REQUEST, MEM_RESERVE, PAGE_READWRITE) == &g_iDummy && !g_pReserve &&
              g_lRescued == 1,
          "virtual: large new reservation is rescued");
    Reset(1);
    Check(!VirtualAllocHook(nullptr, LARGE_REQUEST - 1, MEM_RESERVE, PAGE_READWRITE) && Untouched(),
          "virtual: small request keeps the reserve");
    Reset(1);
    Check(!VirtualAllocHook(&g_iDummy, LARGE_REQUEST, MEM_RESERVE, PAGE_READWRITE) && Untouched(),
          "virtual: a fixed address keeps the reserve");
    Reset(1);
    Check(!VirtualAllocHook(nullptr, LARGE_REQUEST, MEM_COMMIT, PAGE_READWRITE) && Untouched(),
          "virtual: a commit keeps the reserve");
}

static int g_iRedirected = 0;
static PFN_HeapAlloc g_pfnOriginal = nullptr;

static LPVOID WINAPI CountingHeapAlloc(HANDLE a_h, DWORD a_uFlags, SIZE_T a_uSize)
{
    if (a_uSize == 12345)
        g_iRedirected++;
    return g_pfnOriginal(a_h, a_uFlags, a_uSize);
}

static void TestImports()
{
    HMODULE hSelf = ::GetModuleHandleA(nullptr);
    DWORD *pSlot = FindImport(hSelf, "kernel32.DLL", "HeapAlloc");
    Check(pSlot != nullptr, "imports: HeapAlloc found, DLL name in any case");
    Check(!FindImport(hSelf, "KERNEL32.dll", "NoSuchFunction") && !FindImport(hSelf, "nosuch.dll", "HeapAlloc"),
          "imports: unknown name or DLL");
    if (!pSlot)
        return;
    g_pfnOriginal = reinterpret_cast<PFN_HeapAlloc>(*pSlot);
    DWORD uPrevious = 0, uIgnored = 0;
    bool bOk = Redirect(hSelf, "HeapAlloc", reinterpret_cast<void *>(&CountingHeapAlloc), uPrevious);
    void *p = ::HeapAlloc(::GetProcessHeap(), 0, 12345);
    Check(bOk && g_iRedirected == 1 && p && uPrevious == reinterpret_cast<DWORD>(g_pfnOriginal),
          "redirect: calls go through the hook, the old value is returned");
    Redirect(hSelf, "HeapAlloc", reinterpret_cast<void *>(g_pfnOriginal), uIgnored);
    ::HeapFree(::GetProcessHeap(), 0, p);
    Check(*pSlot == uPrevious, "redirect: restored");
    Check(!Redirect(hSelf, "NoSuchFunction", nullptr, uIgnored), "redirect: missing import is refused");
}

int main()
{
    ::InitializeCriticalSection(&g_csReserve);
    TestReserve();
    TestHeapHook();
    TestVirtualHook();
    TestImports();
    std::printf("\n%d checks, %d FAIL\n", g_iChecks, g_iFails);
    return g_iFails;
}
