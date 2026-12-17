// Script_MemReserve.dll without the engine: the reserve, the allocation hooks and the import redirect.
// Include once per binary, after a Log(char const *, ...) function. Tested by tests\MemReserveLogicTest.cpp.
#pragma once

#include <windows.h>

#include <cstring>

namespace
{

SIZE_T const RESERVE_MB = 96;
SIZE_T const RESERVE_SIZE = RESERVE_MB << 20;
SIZE_T const LARGE_REQUEST = 1 << 20;

CRITICAL_SECTION g_csReserve;
void *g_pReserve = nullptr;
volatile LONG g_lReleases = 0;
volatile LONG g_lRescued = 0;
volatile LONG g_lFailedAnyway = 0;

typedef LPVOID(WINAPI *PFN_HeapAlloc)(HANDLE, DWORD, SIZE_T);
typedef LPVOID(WINAPI *PFN_VirtualAlloc)(LPVOID, SIZE_T, DWORD, DWORD);
PFN_HeapAlloc g_pfnHeapAlloc = nullptr;
PFN_VirtualAlloc g_pfnVirtualAlloc = nullptr;

struct SFree
{
    SIZE_T uTotal = 0;
    SIZE_T uLargest = 0;
};

SFree ScanFree()
{
    SFree f;
    MEMORY_BASIC_INFORMATION mbi;
    BYTE *p = reinterpret_cast<BYTE *>(0x10000);
    while (::VirtualQuery(p, &mbi, sizeof(mbi)) == sizeof(mbi))
    {
        if (mbi.State == MEM_FREE)
        {
            f.uTotal += mbi.RegionSize;
            if (mbi.RegionSize > f.uLargest)
                f.uLargest = mbi.RegionSize;
        }
        BYTE *pNext = static_cast<BYTE *>(mbi.BaseAddress) + mbi.RegionSize;
        if (pNext <= p)
            break;
        p = pNext;
    }
    return f;
}

bool TakeReserve(char const *a_strWhy)
{
    ::EnterCriticalSection(&g_csReserve);
    bool bTaken = false;
    if (!g_pReserve)
    {
        g_pReserve = ::VirtualAlloc(nullptr, RESERVE_SIZE, MEM_RESERVE | MEM_TOP_DOWN, PAGE_NOACCESS);
        bTaken = g_pReserve != nullptr;
    }
    void *p = g_pReserve;
    ::LeaveCriticalSection(&g_csReserve);
    if (bTaken)
    {
        SFree f = ScanFree();
        Log("reserve taken (%s): %u MB at %08X; free outside it %u MB, largest free block %u MB", a_strWhy,
            static_cast<unsigned>(RESERVE_MB), reinterpret_cast<DWORD>(p), static_cast<unsigned>(f.uTotal >> 20),
            static_cast<unsigned>(f.uLargest >> 20));
    }
    return bTaken;
}

// Must be called with g_csReserve held (so the re-take thread cannot grab the hole between release and retry).
// Returns true if the reserve was held and has now been released.
bool ReleaseReserveLocked()
{
    void *p = g_pReserve;
    bool bReleased = p && ::VirtualFree(p, 0, MEM_RELEASE);
    if (bReleased)
        g_pReserve = nullptr;
    return bReleased;
}

void OnRescue(char const *a_strApi, SIZE_T a_uSize, void *a_pResult)
{
    LONG n = ::InterlockedIncrement(&g_lReleases);
    if (a_pResult)
        ::InterlockedIncrement(&g_lRescued);
    else
        ::InterlockedIncrement(&g_lFailedAnyway);
    SFree f = ScanFree();
    Log("%s of %u KB failed -> reserve released -> retry %s (at %08X); free now %u MB, largest %u MB (#%ld)",
        a_strApi, static_cast<unsigned>(a_uSize >> 10), a_pResult ? "OK" : "FAILED AGAIN",
        reinterpret_cast<DWORD>(a_pResult), static_cast<unsigned>(f.uTotal >> 20),
        static_cast<unsigned>(f.uLargest >> 20), n);
}

LPVOID WINAPI HeapAllocHook(HANDLE a_hHeap, DWORD a_uFlags, SIZE_T a_uSize)
{
    LPVOID p = g_pfnHeapAlloc(a_hHeap, a_uFlags & ~HEAP_GENERATE_EXCEPTIONS, a_uSize);
    if (!p && a_uSize >= LARGE_REQUEST)
    {
        ::EnterCriticalSection(&g_csReserve);
        bool bReleased = ReleaseReserveLocked();
        if (bReleased)
            p = g_pfnHeapAlloc(a_hHeap, a_uFlags & ~HEAP_GENERATE_EXCEPTIONS, a_uSize);
        ::LeaveCriticalSection(&g_csReserve);
        if (bReleased)
            OnRescue("HeapAlloc", a_uSize, p);
    }
    if (!p && (a_uFlags & HEAP_GENERATE_EXCEPTIONS)) // keep the documented behaviour (SharedBase passes 0)
        return g_pfnHeapAlloc(a_hHeap, a_uFlags, a_uSize);
    return p;
}

LPVOID WINAPI VirtualAllocHook(LPVOID a_pAddress, SIZE_T a_uSize, DWORD a_uType, DWORD a_uProtect)
{
    LPVOID p = g_pfnVirtualAlloc(a_pAddress, a_uSize, a_uType, a_uProtect);
    // Only requests for new address space can profit from the freed hole (a commit inside an existing
    // reservation fails for other reasons).
    if (!p && !a_pAddress && a_uSize >= LARGE_REQUEST && (a_uType & MEM_RESERVE))
    {
        ::EnterCriticalSection(&g_csReserve);
        bool bReleased = ReleaseReserveLocked();
        if (bReleased)
            p = g_pfnVirtualAlloc(a_pAddress, a_uSize, a_uType, a_uProtect);
        ::LeaveCriticalSection(&g_csReserve);
        if (bReleased)
            OnRescue("VirtualAlloc", a_uSize, p);
    }
    return p;
}

DWORD *FindImport(HMODULE a_hModule, char const *a_strDll, char const *a_strName)
{
    BYTE *p = reinterpret_cast<BYTE *>(a_hModule);
    auto *pDos = reinterpret_cast<IMAGE_DOS_HEADER *>(p);
    auto *pNt = reinterpret_cast<IMAGE_NT_HEADERS32 *>(p + pDos->e_lfanew);
    IMAGE_DATA_DIRECTORY const &dir = pNt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    if (!dir.VirtualAddress)
        return nullptr;
    for (auto *pDesc = reinterpret_cast<IMAGE_IMPORT_DESCRIPTOR *>(p + dir.VirtualAddress); pDesc->Name; ++pDesc)
    {
        if (_stricmp(reinterpret_cast<char const *>(p + pDesc->Name), a_strDll) != 0)
            continue;
        auto *pNames = reinterpret_cast<IMAGE_THUNK_DATA32 *>(
            p + (pDesc->OriginalFirstThunk ? pDesc->OriginalFirstThunk : pDesc->FirstThunk));
        auto *pSlots = reinterpret_cast<IMAGE_THUNK_DATA32 *>(p + pDesc->FirstThunk);
        for (; pNames->u1.AddressOfData; ++pNames, ++pSlots)
        {
            if (IMAGE_SNAP_BY_ORDINAL32(pNames->u1.Ordinal))
                continue;
            auto *pName = reinterpret_cast<IMAGE_IMPORT_BY_NAME *>(p + pNames->u1.AddressOfData);
            if (std::strcmp(reinterpret_cast<char const *>(pName->Name), a_strName) == 0)
                return reinterpret_cast<DWORD *>(&pSlots->u1.Function);
        }
    }
    return nullptr;
}

bool Redirect(HMODULE a_hModule, char const *a_strName, void *a_pHook, DWORD &a_uPrevious)
{
    DWORD *pSlot = FindImport(a_hModule, "KERNEL32.dll", a_strName);
    if (!pSlot)
    {
        Log("import %s not found in SharedBase.dll - not redirected", a_strName);
        return false;
    }
    a_uPrevious = *pSlot;
    DWORD uOld = 0;
    if (!::VirtualProtect(pSlot, 4, PAGE_READWRITE, &uOld))
    {
        Log("VirtualProtect failed (%lu) for %s - not redirected", ::GetLastError(), a_strName);
        return false;
    }
    ::InterlockedExchange(reinterpret_cast<LONG volatile *>(pSlot), reinterpret_cast<LONG>(a_pHook));
    ::VirtualProtect(pSlot, 4, uOld, &uOld);
    return true;
}

} // namespace
