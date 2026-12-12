// EscEndDialogLocate.h - finds the game code EscEndDialog needs, without fixed addresses (no SDK).
//
// Version 1.0.0 used fixed RVAs of one Game.dll (CP 1.75.14, 15.01.2022). Since 1.1.0 they are searched:
//   1. vtables of gCHUDViewDialog2 / gCHUDListCtrlDialog by their RTTI names
//      (type descriptor ".?AV<name>@@" -> complete object locator -> vtable);
//   2. the ESC handler = the one slot of the gCHUDViewDialog2 vtable whose code is
//        push edi / lea edi,[ecx+XX] / call FindExit / mov al,1 / pop edi / ret
//      and FindExit must compare [info+28h] (ConditionType) with 33h (End) .. 35h (BackPrevLevel) and call
//      CFFGFCListCtrl::GetItemCount / GetItemData / SetSelectionMark from GFC.dll (checked by import names);
//   3. the click path = the one slot of the gCHUDListCtrlDialog vtable whose code is
//        mov eax,[esp+4] / test eax,eax / je / mov ecx,[ecx+XX] / test ecx,ecx / je / mov [esp+4],eax /
//        jmp gCInfoManager_PS::ExecuteDialogInfo   (the jump target is checked against the Game.dll export).
// Anything not found, or found more than once, is an error: then the mod patches nothing.
//
// Works on a loaded module (in game) and on a file image laid out by RVA (unit test), because absolute
// pointers are converted with SImage::uPtrBase and imports/exports are resolved by name, not by address.
#pragma once

#include <windows.h>

#include <cstdio>
#include <cstring>

namespace escenddialog
{
namespace locate
{

struct SImage
{
    BYTE const *pBase; // address of RVA 0
    DWORD uSize;       // SizeOfImage
    DWORD uPtrBase;    // VA that absolute pointers inside the image refer to (load address in game)
};

struct SResult
{
    DWORD uVtblView;         // RVA of the gCHUDViewDialog2 vtable
    DWORD uVtblList;         // RVA of the gCHUDListCtrlDialog vtable
    DWORD uSlotSelectExit;   // byte offset of the ESC handler slot in the view vtable
    DWORD uSelectExit;       // RVA of the ESC handler
    DWORD uFindExit;         // RVA of the "find and highlight exit entry" function
    DWORD uListOffset;       // offset of the choice list inside the view (lea edi,[ecx+XX])
    DWORD uSlotActivate;     // byte offset of the click-path slot in the list vtable
    DWORD uActivate;         // RVA of the click path
    DWORD uExecuteDialogInfo; // RVA of gCInfoManager_PS::ExecuteDialogInfo (export)
    char strError[192];
};

// Layout of Game.dll CP 1.75.14 (1.75.20108.14, 15.01.2022) - the version 1.0.0 was written for.
inline SResult KnownCp17514()
{
    SResult r = {0x2D0474, 0x2D5E14, 0x10C, 0x808B0, 0x9EE40, 0x10, 0x108, 0x9EE20, 0x1CCE40, ""};
    return r;
}

inline bool SameLayout(SResult const &a, SResult const &b)
{
    return a.uVtblView == b.uVtblView && a.uVtblList == b.uVtblList && a.uSlotSelectExit == b.uSlotSelectExit &&
           a.uSelectExit == b.uSelectExit && a.uFindExit == b.uFindExit && a.uListOffset == b.uListOffset &&
           a.uSlotActivate == b.uSlotActivate && a.uActivate == b.uActivate &&
           a.uExecuteDialogInfo == b.uExecuteDialogInfo;
}

constexpr DWORD MAX_VTABLE_BYTES = 0x800; // 512 slots - far more than both classes have
constexpr DWORD FIND_EXIT_SCAN = 0x80;    // bytes of FindExit that are inspected
constexpr DWORD SELECT_EXIT_SIZE = 13;    // size of the ESC handler pattern
constexpr DWORD ACTIVATE_SIZE = 0x18;     // size of the click-path pattern

namespace detail
{

inline IMAGE_NT_HEADERS32 const *Nt(SImage const &a_Img)
{
    if (a_Img.uSize < 0x400)
        return nullptr;
    auto const *pDos = reinterpret_cast<IMAGE_DOS_HEADER const *>(a_Img.pBase);
    if (pDos->e_magic != IMAGE_DOS_SIGNATURE || pDos->e_lfanew <= 0 ||
        static_cast<DWORD>(pDos->e_lfanew) + sizeof(IMAGE_NT_HEADERS32) > a_Img.uSize)
        return nullptr;
    auto const *pNt = reinterpret_cast<IMAGE_NT_HEADERS32 const *>(a_Img.pBase + pDos->e_lfanew);
    if (pNt->Signature != IMAGE_NT_SIGNATURE || pNt->FileHeader.Machine != IMAGE_FILE_MACHINE_I386 ||
        pNt->OptionalHeader.Magic != IMAGE_NT_OPTIONAL_HDR32_MAGIC)
        return nullptr;
    return pNt;
}

inline bool InImage(SImage const &a_Img, DWORD a_uRva, DWORD a_uLen)
{
    return a_uRva < a_Img.uSize && a_uLen <= a_Img.uSize - a_uRva;
}

inline DWORD U32(SImage const &a_Img, DWORD a_uRva)
{
    DWORD v;
    std::memcpy(&v, a_Img.pBase + a_uRva, 4);
    return v;
}

inline bool IsCodeRva(SImage const &a_Img, DWORD a_uRva, DWORD a_uLen)
{
    IMAGE_NT_HEADERS32 const *pNt = Nt(a_Img);
    IMAGE_SECTION_HEADER const *pSec = IMAGE_FIRST_SECTION(pNt);
    for (WORD i = 0; i < pNt->FileHeader.NumberOfSections; i++)
        if ((pSec[i].Characteristics & IMAGE_SCN_MEM_EXECUTE) && a_uRva >= pSec[i].VirtualAddress &&
            a_uRva + a_uLen <= pSec[i].VirtualAddress + pSec[i].Misc.VirtualSize && InImage(a_Img, a_uRva, a_uLen))
            return true;
    return false;
}

// Absolute pointer (VA) -> RVA, or 0xFFFFFFFF if it does not point into the image.
inline DWORD VaToRva(SImage const &a_Img, DWORD a_uVa)
{
    DWORD uRva = a_uVa - a_Img.uPtrBase;
    return (a_uVa >= a_Img.uPtrBase && uRva < a_Img.uSize) ? uRva : 0xFFFFFFFF;
}

// Calls a_fn(rva) for every 4-byte aligned position in readable, non-executable, non-discardable sections.
template <typename F>
inline void ForEachDataDword(SImage const &a_Img, F a_fn)
{
    IMAGE_NT_HEADERS32 const *pNt = Nt(a_Img);
    IMAGE_SECTION_HEADER const *pSec = IMAGE_FIRST_SECTION(pNt);
    for (WORD i = 0; i < pNt->FileHeader.NumberOfSections; i++)
    {
        DWORD c = pSec[i].Characteristics;
        if ((c & IMAGE_SCN_MEM_EXECUTE) || (c & IMAGE_SCN_MEM_DISCARDABLE) || !(c & IMAGE_SCN_MEM_READ))
            continue;
        DWORD uStart = (pSec[i].VirtualAddress + 3) & ~3u;
        DWORD uEnd = pSec[i].VirtualAddress + pSec[i].Misc.VirtualSize;
        if (uEnd > a_Img.uSize)
            uEnd = a_Img.uSize;
        for (DWORD uRva = uStart; uRva + 4 <= uEnd; uRva += 4)
            if (!a_fn(uRva))
                return;
    }
}

inline DWORD FindExport(SImage const &a_Img, char const *a_strName)
{
    IMAGE_NT_HEADERS32 const *pNt = Nt(a_Img);
    IMAGE_DATA_DIRECTORY const &dir = pNt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_EXPORT];
    if (!dir.VirtualAddress || !InImage(a_Img, dir.VirtualAddress, sizeof(IMAGE_EXPORT_DIRECTORY)))
        return 0;
    auto const *pExp = reinterpret_cast<IMAGE_EXPORT_DIRECTORY const *>(a_Img.pBase + dir.VirtualAddress);
    if (!InImage(a_Img, pExp->AddressOfNames, pExp->NumberOfNames * 4) ||
        !InImage(a_Img, pExp->AddressOfNameOrdinals, pExp->NumberOfNames * 2) ||
        !InImage(a_Img, pExp->AddressOfFunctions, pExp->NumberOfFunctions * 4))
        return 0;
    size_t uLen = std::strlen(a_strName) + 1;
    for (DWORD i = 0; i < pExp->NumberOfNames; i++)
    {
        DWORD uNameRva = U32(a_Img, pExp->AddressOfNames + i * 4);
        if (!InImage(a_Img, uNameRva, static_cast<DWORD>(uLen)) ||
            std::memcmp(a_Img.pBase + uNameRva, a_strName, uLen) != 0)
            continue;
        WORD uOrd;
        std::memcpy(&uOrd, a_Img.pBase + pExp->AddressOfNameOrdinals + i * 2, 2);
        return uOrd < pExp->NumberOfFunctions ? U32(a_Img, pExp->AddressOfFunctions + uOrd * 4) : 0;
    }
    return 0;
}

// Is the IAT slot at a_uSlotRva the import a_strDll!a_strName? Uses the import names (OriginalFirstThunk),
// so it works in memory (bound IAT) and in a file image alike.
inline bool IsImportSlot(SImage const &a_Img, char const *a_strDll, char const *a_strName, DWORD a_uSlotRva)
{
    IMAGE_NT_HEADERS32 const *pNt = Nt(a_Img);
    IMAGE_DATA_DIRECTORY const &dir = pNt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    if (!dir.VirtualAddress)
        return false;
    for (DWORD uDesc = dir.VirtualAddress; InImage(a_Img, uDesc, sizeof(IMAGE_IMPORT_DESCRIPTOR));
         uDesc += sizeof(IMAGE_IMPORT_DESCRIPTOR))
    {
        auto const *pDesc = reinterpret_cast<IMAGE_IMPORT_DESCRIPTOR const *>(a_Img.pBase + uDesc);
        if (!pDesc->Name)
            break;
        if (!InImage(a_Img, pDesc->Name, 1) ||
            ::lstrcmpiA(reinterpret_cast<char const *>(a_Img.pBase + pDesc->Name), a_strDll) != 0)
            continue;
        DWORD uNames = pDesc->OriginalFirstThunk, uSlots = pDesc->FirstThunk;
        if (!uNames || a_uSlotRva < uSlots || (a_uSlotRva - uSlots) % 4 != 0)
            continue;
        DWORD uEntry = uNames + (a_uSlotRva - uSlots);
        if (!InImage(a_Img, uEntry, 4))
            continue;
        // walk to make sure the entry is inside the (zero-terminated) thunk list
        for (DWORD u = uNames; u <= uEntry; u += 4)
            if (!InImage(a_Img, u, 4) || U32(a_Img, u) == 0)
                return false;
        DWORD uThunk = U32(a_Img, uEntry);
        if (uThunk & IMAGE_ORDINAL_FLAG32)
            return false;
        size_t uLen = std::strlen(a_strName) + 1;
        return InImage(a_Img, uThunk + 2, static_cast<DWORD>(uLen)) &&
               std::memcmp(a_Img.pBase + uThunk + 2, a_strName, uLen) == 0;
    }
    return false;
}

// RTTI name -> the vtable whose complete object locator has offset 0. 0 = not found / not unique.
inline DWORD FindVtable(SImage const &a_Img, char const *a_strName, char *a_strWhy, size_t a_uWhy)
{
    DWORD const uLen = static_cast<DWORD>(std::strlen(a_strName) + 1);
    DWORD uTypeDesc = 0;
    int iTd = 0;
    ForEachDataDword(a_Img, [&](DWORD uRva) {
        // type descriptor: { pVFTable, spare, char name[] } -> name at +8, descriptor 4-aligned
        if (uRva >= 8 && InImage(a_Img, uRva, uLen) && std::memcmp(a_Img.pBase + uRva, a_strName, uLen) == 0)
        {
            uTypeDesc = uRva - 8;
            iTd++;
        }
        return true;
    });
    if (iTd != 1)
    {
        std::snprintf(a_strWhy, a_uWhy, "RTTI type '%s' found %d times", a_strName, iTd);
        return 0;
    }

    DWORD const uTdVa = a_Img.uPtrBase + uTypeDesc;
    DWORD uVtbl = 0;
    int iVt = 0;
    ForEachDataDword(a_Img, [&](DWORD uRva) {
        // complete object locator: { signature=0, offset, cdOffset, pTypeDescriptor, pClassDescriptor }
        if (uRva < 12 || U32(a_Img, uRva) != uTdVa)
            return true;
        DWORD uCol = uRva - 12;
        if (U32(a_Img, uCol) != 0 || U32(a_Img, uCol + 4) != 0)
            return true;
        DWORD const uColVa = a_Img.uPtrBase + uCol;
        ForEachDataDword(a_Img, [&](DWORD uRef) {
            if (U32(a_Img, uRef) == uColVa && InImage(a_Img, uRef + 4, 4))
            {
                DWORD uFirst = VaToRva(a_Img, U32(a_Img, uRef + 4));
                if (uFirst != 0xFFFFFFFF && IsCodeRva(a_Img, uFirst, 1))
                {
                    uVtbl = uRef + 4;
                    iVt++;
                }
            }
            return true;
        });
        return true;
    });
    if (iVt != 1)
    {
        std::snprintf(a_strWhy, a_uWhy, "vtable of '%s' found %d times", a_strName, iVt);
        return 0;
    }
    return uVtbl;
}

inline bool HasBytes(SImage const &a_Img, DWORD a_uRva, DWORD a_uLen, BYTE const *a_pBytes, DWORD a_uCount,
                     DWORD *a_pAt = nullptr)
{
    for (DWORD i = 0; i + a_uCount <= a_uLen; i++)
        if (std::memcmp(a_Img.pBase + a_uRva + i, a_pBytes, a_uCount) == 0)
        {
            if (a_pAt)
                *a_pAt = a_uRva + i;
            return true;
        }
    return false;
}

// Does the range use the GFC.dll import a_strName? Either directly, call dword ptr ds:[slot] (FF 15 disp32),
// or via a register, mov reg,dword ptr ds:[slot] (8B 05/0D/15/1D/2D/35/3D disp32) followed by call reg -
// MSVC uses the second form for imports called in a loop (GetItemData in FindExit).
inline bool CallsImport(SImage const &a_Img, DWORD a_uRva, DWORD a_uLen, char const *a_strName)
{
    for (DWORD i = 0; i + 6 <= a_uLen; i++)
    {
        BYTE const *p = a_Img.pBase + a_uRva + i;
        bool bCall = p[0] == 0xFF && p[1] == 0x15;
        bool bLoad = p[0] == 0x8B && (p[1] & 0xC7) == 0x05;
        if (!bCall && !bLoad)
            continue;
        DWORD uVa;
        std::memcpy(&uVa, p + 2, 4);
        DWORD uSlot = VaToRva(a_Img, uVa);
        if (uSlot != 0xFFFFFFFF && IsImportSlot(a_Img, "GFC.dll", a_strName, uSlot))
            return true;
    }
    return false;
}

// FindExit: walks the list and highlights the first entry with ConditionType 51..53.
inline bool IsFindExit(SImage const &a_Img, DWORD a_uRva)
{
    if (!IsCodeRva(a_Img, a_uRva, FIND_EXIT_SCAN))
        return false;
    static BYTE const s_arrCmpLow[] = {0x8B, 0x40, 0x28, 0x83, 0xF8, 0x33}; // mov eax,[eax+28h] / cmp eax,33h
    static BYTE const s_arrCmpHigh[] = {0x83, 0xF8, 0x35};                  // cmp eax,35h
    DWORD uAt = 0;
    return HasBytes(a_Img, a_uRva, FIND_EXIT_SCAN, s_arrCmpLow, sizeof(s_arrCmpLow), &uAt) &&
           HasBytes(a_Img, uAt, FIND_EXIT_SCAN - (uAt - a_uRva), s_arrCmpHigh, sizeof(s_arrCmpHigh)) &&
           CallsImport(a_Img, a_uRva, FIND_EXIT_SCAN, "?GetItemCount@CFFGFCListCtrl@@QBEHXZ") &&
           CallsImport(a_Img, a_uRva, FIND_EXIT_SCAN, "?GetItemData@CFFGFCListCtrl@@QBEPAXH@Z") &&
           CallsImport(a_Img, a_uRva, FIND_EXIT_SCAN, "?SetSelectionMark@CFFGFCListCtrl@@QAEHH@Z");
}

// ESC handler: push edi / lea edi,[ecx+XX] / call FindExit / mov al,1 / pop edi / ret
inline bool IsSelectExit(SImage const &a_Img, DWORD a_uRva, DWORD *a_pListOffset, DWORD *a_pFindExit)
{
    if (!IsCodeRva(a_Img, a_uRva, SELECT_EXIT_SIZE))
        return false;
    BYTE const *p = a_Img.pBase + a_uRva;
    if (p[0] != 0x57 || p[1] != 0x8D || p[2] != 0x79 || p[4] != 0xE8 || p[9] != 0xB0 || p[10] != 0x01 ||
        p[11] != 0x5F || p[12] != 0xC3)
        return false;
    DWORD uRel;
    std::memcpy(&uRel, p + 5, 4);
    DWORD uTarget = a_uRva + 9 + uRel;
    if (!IsFindExit(a_Img, uTarget))
        return false;
    *a_pListOffset = p[3];
    *a_pFindExit = uTarget;
    return true;
}

// Click path: mov eax,[esp+4] / test eax,eax / je / mov ecx,[ecx+XX] / test ecx,ecx / je /
//             mov [esp+4],eax / jmp ExecuteDialogInfo
inline bool IsActivate(SImage const &a_Img, DWORD a_uRva, DWORD a_uExecuteDialogInfo)
{
    if (!IsCodeRva(a_Img, a_uRva, ACTIVATE_SIZE))
        return false;
    static BYTE const s_arrHead[] = {0x8B, 0x44, 0x24, 0x04, 0x85, 0xC0, 0x74};
    static BYTE const s_arrMid[] = {0x85, 0xC9, 0x74};
    static BYTE const s_arrTail[] = {0x89, 0x44, 0x24, 0x04, 0xE9};
    BYTE const *p = a_Img.pBase + a_uRva;
    if (std::memcmp(p, s_arrHead, sizeof(s_arrHead)) != 0 || p[8] != 0x8B || p[9] != 0x49 ||
        std::memcmp(p + 11, s_arrMid, sizeof(s_arrMid)) != 0 || std::memcmp(p + 15, s_arrTail, sizeof(s_arrTail)) != 0)
        return false;
    DWORD uRel;
    std::memcpy(&uRel, p + 20, 4);
    return a_uRva + ACTIVATE_SIZE + uRel == a_uExecuteDialogInfo;
}

} // namespace detail

// Finds everything. Returns false and fills a_pResult->strError if anything is missing or ambiguous.
// In game, call it inside __try: it reads only the image, but a broken image must not crash the game.
inline bool Locate(SImage const &a_Img, SResult *a_pResult)
{
    using namespace detail;
    SResult r = {};
    *a_pResult = r;
    char *strErr = a_pResult->strError;
    size_t const uErr = sizeof(a_pResult->strError);
    if (!Nt(a_Img))
    {
        std::snprintf(strErr, uErr, "not a 32-bit PE image");
        return false;
    }

    r.uExecuteDialogInfo = FindExport(a_Img, "?ExecuteDialogInfo@gCInfoManager_PS@@QAE_NPAVgCInfo_PS@@@Z");
    if (!r.uExecuteDialogInfo || !IsCodeRva(a_Img, r.uExecuteDialogInfo, 1))
    {
        std::snprintf(strErr, uErr, "export gCInfoManager_PS::ExecuteDialogInfo not found");
        return false;
    }

    r.uVtblView = FindVtable(a_Img, ".?AVgCHUDViewDialog2@@", strErr, uErr);
    if (!r.uVtblView)
        return false;
    r.uVtblList = FindVtable(a_Img, ".?AVgCHUDListCtrlDialog@@", strErr, uErr);
    if (!r.uVtblList)
        return false;

    int iEsc = 0;
    for (DWORD uOff = 0; uOff < MAX_VTABLE_BYTES && InImage(a_Img, r.uVtblView + uOff, 4); uOff += 4)
    {
        DWORD uFn = VaToRva(a_Img, U32(a_Img, r.uVtblView + uOff));
        if (uFn == 0xFFFFFFFF || !IsCodeRva(a_Img, uFn, 1))
            break; // end of the vtable
        DWORD uListOffset = 0, uFindExit = 0;
        if (IsSelectExit(a_Img, uFn, &uListOffset, &uFindExit))
        {
            // counted per slot: two matching slots (even with the same function) make the choice a guess
            iEsc++;
            r.uSlotSelectExit = uOff;
            r.uSelectExit = uFn;
            r.uListOffset = uListOffset;
            r.uFindExit = uFindExit;
        }
    }
    if (iEsc != 1)
    {
        std::snprintf(strErr, uErr, "ESC handler in the gCHUDViewDialog2 vtable found %d times", iEsc);
        return false;
    }

    int iAct = 0;
    for (DWORD uOff = 0; uOff < MAX_VTABLE_BYTES && InImage(a_Img, r.uVtblList + uOff, 4); uOff += 4)
    {
        DWORD uFn = VaToRva(a_Img, U32(a_Img, r.uVtblList + uOff));
        if (uFn == 0xFFFFFFFF || !IsCodeRva(a_Img, uFn, 1))
            break;
        if (IsActivate(a_Img, uFn, r.uExecuteDialogInfo))
        {
            iAct++;
            r.uSlotActivate = uOff;
            r.uActivate = uFn;
        }
    }
    if (iAct != 1)
    {
        std::snprintf(strErr, uErr, "click path in the gCHUDListCtrlDialog vtable found %d times", iAct);
        return false;
    }

    *a_pResult = r;
    return true;
}

// Image description of a module loaded in this process.
inline SImage ImageOfModule(HMODULE a_hModule)
{
    SImage img = {reinterpret_cast<BYTE const *>(a_hModule), 0x400, reinterpret_cast<DWORD>(a_hModule)};
    if (IMAGE_NT_HEADERS32 const *pNt = detail::Nt(img))
        img.uSize = pNt->OptionalHeader.SizeOfImage;
    else
        img.uSize = 0;
    return img;
}

} // namespace locate
} // namespace escenddialog
