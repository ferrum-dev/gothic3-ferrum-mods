// Runtime conflict check for Script_EscEndDialog.dll.
// Compares Game.dll in memory with Game.dll on disk (relocations applied, import table skipped)
// and writes every modified range to the log, marking ranges that touch code this mod relies on.
// Read-only: it never writes to game memory.
#pragma once

#include <windows.h>

#include <cstdio>
#include <vector>

namespace selfcheck
{

using FLog = void (*)(char const *, ...);

struct SWatchedRange
{
    DWORD uRvaBegin;
    DWORD uRvaEnd;
    char const *strName;
};

inline char const *ModuleNameAt(DWORD a_uAddress, char *a_strBuffer, DWORD a_uSize)
{
    HMODULE hModule = nullptr;
    a_strBuffer[0] = 0;
    if (::GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                             reinterpret_cast<LPCSTR>(a_uAddress), &hModule) &&
        hModule)
    {
        char strPath[MAX_PATH];
        if (::GetModuleFileNameA(hModule, strPath, MAX_PATH))
        {
            char const *p = strPath;
            for (char const *q = strPath; *q; ++q)
                if (*q == '\\' || *q == '/')
                    p = q + 1;
            lstrcpynA(a_strBuffer, p, a_uSize);
            return a_strBuffer;
        }
    }
    lstrcpynA(a_strBuffer, "<no module>", a_uSize);
    return a_strBuffer;
}

// Returns the number of modified ranges that overlap a watched range.
// a_strFileOverride: compare with this file instead of the module's own file (used by the offline unit test).
inline int ScanModule(HMODULE a_hModule, char const *a_strLabel, SWatchedRange const *a_pWatched, int a_iWatchedCount,
                      DWORD a_uOwnPatchRva, FLog a_Log, char const *a_strFileOverride = nullptr)
{
    BYTE const *pMem = reinterpret_cast<BYTE const *>(a_hModule);
    char strPath[MAX_PATH];
    if (a_strFileOverride)
        lstrcpynA(strPath, a_strFileOverride, MAX_PATH);
    else if (!::GetModuleFileNameA(a_hModule, strPath, MAX_PATH))
        return -1;

    FILE *pFile = std::fopen(strPath, "rb");
    if (!pFile)
    {
        a_Log("selfcheck: cannot open %s", strPath);
        return -1;
    }
    std::fseek(pFile, 0, SEEK_END);
    long iSize = std::ftell(pFile);
    std::fseek(pFile, 0, SEEK_SET);
    std::vector<BYTE> arrFile(static_cast<size_t>(iSize));
    size_t uRead = std::fread(arrFile.data(), 1, arrFile.size(), pFile);
    std::fclose(pFile);
    if (uRead != arrFile.size())
        return -1;

    auto const *pDos = reinterpret_cast<IMAGE_DOS_HEADER const *>(arrFile.data());
    auto const *pNt = reinterpret_cast<IMAGE_NT_HEADERS32 const *>(arrFile.data() + pDos->e_lfanew);
    auto const *pSec = IMAGE_FIRST_SECTION(pNt);
    WORD uSecCount = pNt->FileHeader.NumberOfSections;
    DWORD uDelta = reinterpret_cast<DWORD>(pMem) - pNt->OptionalHeader.ImageBase;

    auto RvaToOffset = [&](DWORD a_uRva) -> long {
        for (WORD i = 0; i < uSecCount; i++)
            if (a_uRva >= pSec[i].VirtualAddress && a_uRva < pSec[i].VirtualAddress + pSec[i].SizeOfRawData)
                return static_cast<long>(a_uRva - pSec[i].VirtualAddress + pSec[i].PointerToRawData);
        return -1;
    };

    // Image of the file as the loader would map it (only raw section data, relocated).
    DWORD uImageSize = pNt->OptionalHeader.SizeOfImage;
    std::vector<BYTE> arrImage(uImageSize, 0);
    std::vector<BYTE> arrSkip(uImageSize, 0);
    for (WORD i = 0; i < uSecCount; i++)
    {
        DWORD uCopy = (pSec[i].SizeOfRawData < pSec[i].Misc.VirtualSize) ? pSec[i].SizeOfRawData
                                                                        : pSec[i].Misc.VirtualSize;
        if (pSec[i].PointerToRawData + uCopy <= arrFile.size() && pSec[i].VirtualAddress + uCopy <= uImageSize)
            memcpy(&arrImage[pSec[i].VirtualAddress], &arrFile[pSec[i].PointerToRawData], uCopy);
    }
    IMAGE_DATA_DIRECTORY const &Reloc = pNt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_BASERELOC];
    for (DWORD uPos = 0; uPos + sizeof(IMAGE_BASE_RELOCATION) <= Reloc.Size;)
    {
        long iOff = RvaToOffset(Reloc.VirtualAddress + uPos);
        if (iOff < 0)
            break;
        auto const *pBlock = reinterpret_cast<IMAGE_BASE_RELOCATION const *>(&arrFile[iOff]);
        if (pBlock->SizeOfBlock < sizeof(IMAGE_BASE_RELOCATION))
            break;
        DWORD uCount = (pBlock->SizeOfBlock - sizeof(IMAGE_BASE_RELOCATION)) / sizeof(WORD);
        WORD const *pEntries = reinterpret_cast<WORD const *>(pBlock + 1);
        for (DWORD j = 0; j < uCount; j++)
        {
            if ((pEntries[j] >> 12) != IMAGE_REL_BASED_HIGHLOW)
                continue;
            DWORD uRva = pBlock->VirtualAddress + (pEntries[j] & 0xFFF);
            if (uRva + 4 <= uImageSize)
                *reinterpret_cast<DWORD *>(&arrImage[uRva]) += uDelta;
        }
        uPos += pBlock->SizeOfBlock;
    }
    // The loader fills the import address table; skip it.
    IMAGE_DATA_DIRECTORY const &Iat = pNt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IAT];
    for (DWORD r = Iat.VirtualAddress; r < Iat.VirtualAddress + Iat.Size && r < uImageSize; r++)
        arrSkip[r] = 1;

    int iTotal = 0;
    int iWatchedHits = 0;
    for (WORD i = 0; i < uSecCount; i++)
    {
        DWORD uChars = pSec[i].Characteristics;
        bool bCode = (uChars & IMAGE_SCN_MEM_EXECUTE) != 0;
        bool bReadOnlyData = !bCode && (uChars & IMAGE_SCN_MEM_WRITE) == 0 && (uChars & IMAGE_SCN_MEM_READ);
        if (!bCode && !bReadOnlyData) // .data changes at runtime by design
            continue;
        DWORD uBegin = pSec[i].VirtualAddress;
        DWORD uEnd = uBegin + ((pSec[i].SizeOfRawData < pSec[i].Misc.VirtualSize) ? pSec[i].SizeOfRawData
                                                                                 : pSec[i].Misc.VirtualSize);
        if (pSec[i].Name[0] == '.' && pSec[i].Name[1] == 'r' && pSec[i].Name[2] == 'e' && pSec[i].Name[3] == 'l')
            continue; // .reloc

        DWORD r = uBegin;
        while (r < uEnd)
        {
            if (arrSkip[r] || pMem[r] == arrImage[r])
            {
                r++;
                continue;
            }
            DWORD uRangeBegin = r;
            DWORD uLastDiff = r;
            while (r < uEnd && r - uLastDiff <= 8)
            {
                if (!arrSkip[r] && pMem[r] != arrImage[r])
                    uLastDiff = r;
                r++;
            }
            DWORD uRangeEnd = uLastDiff + 1;
            iTotal++;

            char const *strWatched = nullptr;
            for (int w = 0; w < a_iWatchedCount; w++)
                if (uRangeBegin < a_pWatched[w].uRvaEnd && uRangeEnd > a_pWatched[w].uRvaBegin)
                    strWatched = a_pWatched[w].strName;
            // Own 4-byte pointer patch: any overlap (a changed pointer may differ in only 1-3 bytes).
            bool bOwn = a_uOwnPatchRva != 0 && uRangeBegin < a_uOwnPatchRva + 4 && uRangeEnd > a_uOwnPatchRva;

            char strTarget[160] = "";
            BYTE const *p = pMem + uRangeBegin;
            if (bCode && (p[0] == 0xE9 || p[0] == 0xE8))
            {
                DWORD uDest = reinterpret_cast<DWORD>(p) + 5 + *reinterpret_cast<long const *>(p + 1);
                char strMod[MAX_PATH];
                std::snprintf(strTarget, sizeof(strTarget), " %s -> %08X in %s", p[0] == 0xE9 ? "jmp" : "call", uDest,
                              ModuleNameAt(uDest, strMod, MAX_PATH));
            }
            else if (!bCode && uRangeEnd - uRangeBegin <= 4)
            {
                DWORD uValue = *reinterpret_cast<DWORD const *>(pMem + (uRangeBegin & ~3u));
                char strMod[MAX_PATH];
                std::snprintf(strTarget, sizeof(strTarget), " pointer -> %08X in %s", uValue,
                              ModuleNameAt(uValue, strMod, MAX_PATH));
            }

            if (bOwn)
                a_Log("selfcheck:   %s+%06X..%06X (%.8s) own patch (gCHUDViewDialog2 slot +0x10C)%s", a_strLabel, uRangeBegin,
                      uRangeEnd, pSec[i].Name, strTarget);
            else if (strWatched)
            {
                iWatchedHits++;
                a_Log("selfcheck: ! %s+%06X..%06X (%.8s) CONFLICT: modified by someone else, touches %s%s", a_strLabel,
                      uRangeBegin, uRangeEnd, pSec[i].Name, strWatched, strTarget);
            }
            else if (iTotal <= 300)
                a_Log("selfcheck:   %s+%06X..%06X (%.8s) modified by another mod%s", a_strLabel, uRangeBegin, uRangeEnd,
                      pSec[i].Name, strTarget);
        }
    }
    a_Log("selfcheck: %s modified ranges: %d total, %d touch code this mod uses", a_strLabel, iTotal, iWatchedHits);
    return iWatchedHits;
}

} // namespace selfcheck
