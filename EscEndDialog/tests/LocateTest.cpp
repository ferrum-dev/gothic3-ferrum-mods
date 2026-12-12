// Offline unit test for EscEndDialogLocate.h (x86 or x64, runs outside the game, read-only).
//
//   EscEndDialog_LocateTest.exe <path\Game.dll>           - unit test, exit code = number of FAILs
//   EscEndDialog_LocateTest.exe <path\Game.dll> --print   - only print what was found (key=value), used by
//                                                            Test-EscEndDialog.ps1; exit code 0 = found
//
// The Game.dll file is read into memory and laid out by RVA like the loader does. Nothing is loaded or
// executed, and only in-memory copies are modified:
//   - the real file (at its preferred base and relocated to another base) must give the known
//     CP 1.75.14 layout when it is that Game.dll, and in any case a complete result;
//   - the ESC handler moved to another vtable slot must still be found;
//   - changed code, a changed RTTI name, a wrong jump target or a duplicate slot must be refused.
#include <windows.h>

#include <cstdio>
#include <cstring>
#include <vector>

#include "../mod/EscEndDialogLocate.h"

namespace loc = escenddialog::locate;

static int g_iFails = 0;

static void Check(bool a_bOk, char const *a_strWhat)
{
    std::printf("[%s] %s\n", a_bOk ? "PASS" : "FAIL", a_strWhat);
    if (!a_bOk)
        g_iFails++;
}

// File -> image laid out by RVA (headers + raw section data), optionally relocated to a_uNewBase.
static bool BuildImage(char const *a_strPath, DWORD a_uNewBase, std::vector<BYTE> &a_arrImage, DWORD &a_uBase)
{
    FILE *f = std::fopen(a_strPath, "rb");
    if (!f)
        return false;
    std::vector<BYTE> arrFile;
    BYTE buf[65536];
    size_t n;
    while ((n = std::fread(buf, 1, sizeof(buf), f)) > 0)
        arrFile.insert(arrFile.end(), buf, buf + n);
    std::fclose(f);
    if (arrFile.size() < 0x400)
        return false;

    auto const *pDos = reinterpret_cast<IMAGE_DOS_HEADER const *>(arrFile.data());
    auto const *pNt = reinterpret_cast<IMAGE_NT_HEADERS32 const *>(arrFile.data() + pDos->e_lfanew);
    if (pNt->Signature != IMAGE_NT_SIGNATURE || pNt->OptionalHeader.Magic != IMAGE_NT_OPTIONAL_HDR32_MAGIC)
        return false;
    a_arrImage.assign(pNt->OptionalHeader.SizeOfImage, 0);
    std::memcpy(a_arrImage.data(), arrFile.data(), pNt->OptionalHeader.SizeOfHeaders);
    auto const *pSec = IMAGE_FIRST_SECTION(pNt);
    for (WORD i = 0; i < pNt->FileHeader.NumberOfSections; i++)
    {
        DWORD uSize = pSec[i].SizeOfRawData;
        if (uSize > pSec[i].Misc.VirtualSize && pSec[i].Misc.VirtualSize)
            uSize = pSec[i].Misc.VirtualSize;
        if (pSec[i].PointerToRawData + uSize > arrFile.size() || pSec[i].VirtualAddress + uSize > a_arrImage.size())
            return false;
        std::memcpy(a_arrImage.data() + pSec[i].VirtualAddress, arrFile.data() + pSec[i].PointerToRawData, uSize);
    }

    a_uBase = pNt->OptionalHeader.ImageBase;
    if (a_uNewBase && a_uNewBase != a_uBase)
    {
        // apply IMAGE_REL_BASED_HIGHLOW relocations, as the loader would at another base
        DWORD const uDelta = a_uNewBase - a_uBase;
        IMAGE_DATA_DIRECTORY const &dir = pNt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_BASERELOC];
        DWORD uPos = dir.VirtualAddress, uEnd = dir.VirtualAddress + dir.Size;
        if (!uPos)
            return false;
        while (uPos + 8 <= uEnd)
        {
            auto const *pBlock = reinterpret_cast<IMAGE_BASE_RELOCATION const *>(a_arrImage.data() + uPos);
            if (pBlock->SizeOfBlock < 8)
                break;
            auto const *pEntries = reinterpret_cast<WORD const *>(pBlock + 1);
            DWORD uCount = (pBlock->SizeOfBlock - 8) / 2;
            for (DWORD i = 0; i < uCount; i++)
                if ((pEntries[i] >> 12) == IMAGE_REL_BASED_HIGHLOW)
                {
                    DWORD uRva = pBlock->VirtualAddress + (pEntries[i] & 0xFFF), v;
                    std::memcpy(&v, a_arrImage.data() + uRva, 4);
                    v += uDelta;
                    std::memcpy(a_arrImage.data() + uRva, &v, 4);
                }
            uPos += pBlock->SizeOfBlock;
        }
        a_uBase = a_uNewBase;
    }
    return true;
}

static loc::SImage ImageOf(std::vector<BYTE> const &a_arr, DWORD a_uBase)
{
    loc::SImage img = {a_arr.data(), static_cast<DWORD>(a_arr.size()), a_uBase};
    return img;
}

static void PutU32(std::vector<BYTE> &a_arr, DWORD a_uRva, DWORD a_uValue)
{
    std::memcpy(a_arr.data() + a_uRva, &a_uValue, 4);
}

static DWORD GetU32(std::vector<BYTE> const &a_arr, DWORD a_uRva)
{
    DWORD v;
    std::memcpy(&v, a_arr.data() + a_uRva, 4);
    return v;
}

static void PrintResult(loc::SResult const &r)
{
    std::printf("VtblView=0x%X\nVtblList=0x%X\nSlotSelectExit=0x%X\nSelectExit=0x%X\nFindExit=0x%X\n"
                "ListOffset=0x%X\nSlotActivate=0x%X\nActivate=0x%X\nExecuteDialogInfo=0x%X\n",
                r.uVtblView, r.uVtblList, r.uSlotSelectExit, r.uSelectExit, r.uFindExit, r.uListOffset,
                r.uSlotActivate, r.uActivate, r.uExecuteDialogInfo);
}

// Runs Locate on a modified copy and expects it to be refused.
template <typename F>
static void ExpectRefused(std::vector<BYTE> const &a_arrImage, DWORD a_uBase, char const *a_strWhat, F a_fnModify)
{
    std::vector<BYTE> arr = a_arrImage;
    a_fnModify(arr);
    loc::SResult r;
    bool bOk = loc::Locate(ImageOf(arr, a_uBase), &r);
    char strLine[320];
    std::snprintf(strLine, sizeof(strLine), "%s -> refused (%s)", a_strWhat, bOk ? "NOT refused" : r.strError);
    Check(!bOk, strLine);
}

int main(int argc, char **argv)
{
    if (argc < 2)
    {
        std::printf("usage: EscEndDialog_LocateTest.exe <path\\Game.dll> [--print]\n");
        return 1;
    }
    bool const bPrint = argc > 2 && std::strcmp(argv[2], "--print") == 0;

    std::vector<BYTE> arrImage;
    DWORD uBase = 0;
    if (!BuildImage(argv[1], 0, arrImage, uBase))
    {
        std::printf(bPrint ? "Error=cannot read %s\n" : "[FAIL] cannot read %s as a 32-bit PE file\n", argv[1]);
        return 1;
    }

    loc::SResult r;
    bool bOk = loc::Locate(ImageOf(arrImage, uBase), &r);
    if (bPrint)
    {
        if (!bOk)
        {
            std::printf("Error=%s\n", r.strError);
            return 1;
        }
        PrintResult(r);
        std::printf("Known=%d\n", loc::SameLayout(r, loc::KnownCp17514()) ? 1 : 0);
        return 0;
    }

    std::printf("Game.dll: %s\n", argv[1]);
    Check(bOk, bOk ? "everything found in the real file" : r.strError);
    if (!bOk)
        return g_iFails;
    PrintResult(r);
    bool const bKnown = loc::SameLayout(r, loc::KnownCp17514());
    if (bKnown)
        Check(true, "result = known CP 1.75.14 layout (the fixed addresses of version 1.0.0)");
    else
        std::printf("       (not the CP 1.75.14 Game.dll: layout differs from the 1.0.0 constants, which is fine)\n");

    // relocated to another base: absolute pointers change, the RVAs found must not
    {
        std::vector<BYTE> arrMoved;
        DWORD uMovedBase = 0;
        bool bBuilt = BuildImage(argv[1], 0x30000000, arrMoved, uMovedBase);
        loc::SResult m;
        bool bMoved = bBuilt && loc::Locate(ImageOf(arrMoved, uMovedBase), &m);
        Check(bMoved && loc::SameLayout(m, r), "relocated to base 0x30000000 -> same result");
    }

    // ESC handler moved to another slot (as if the class had one virtual method less): swap with the previous
    // slot (on CP 1.75.14 the ESC handler is the last slot of the vtable, so there is no next one)
    {
        std::vector<BYTE> arr = arrImage;
        DWORD uA = r.uVtblView + r.uSlotSelectExit, uB = uA - 4;
        DWORD vA = GetU32(arr, uA), vB = GetU32(arr, uB);
        PutU32(arr, uA, vB);
        PutU32(arr, uB, vA);
        loc::SResult m;
        bool bMoved = loc::Locate(ImageOf(arr, uBase), &m);
        Check(bMoved && m.uSlotSelectExit == r.uSlotSelectExit - 4 && m.uSelectExit == r.uSelectExit,
              "ESC handler moved to the previous vtable slot -> found in the new slot");
    }
    // click path moved to another slot
    {
        std::vector<BYTE> arr = arrImage;
        DWORD uA = r.uVtblList + r.uSlotActivate, uB = uA - 4;
        DWORD vA = GetU32(arr, uA), vB = GetU32(arr, uB);
        PutU32(arr, uA, vB);
        PutU32(arr, uB, vA);
        loc::SResult m;
        bool bMoved = loc::Locate(ImageOf(arr, uBase), &m);
        Check(bMoved && m.uSlotActivate == r.uSlotActivate - 4 && m.uActivate == r.uActivate,
              "click path moved to the previous vtable slot -> found in the new slot");
    }

    ExpectRefused(arrImage, uBase, "ESC handler code changed (lea -> nop)",
                  [&](std::vector<BYTE> &a) { a[r.uSelectExit + 1] = 0x90; });
    ExpectRefused(arrImage, uBase, "exit check changed (cmp eax,33h -> 34h)", [&](std::vector<BYTE> &a) {
        for (DWORD i = 0; i < loc::FIND_EXIT_SCAN; i++)
            if (a[r.uFindExit + i] == 0x83 && a[r.uFindExit + i + 1] == 0xF8 && a[r.uFindExit + i + 2] == 0x33)
            {
                a[r.uFindExit + i + 2] = 0x34;
                break;
            }
    });
    ExpectRefused(arrImage, uBase, "ConditionType offset changed ([eax+28h] -> [eax+2Ch])", [&](std::vector<BYTE> &a) {
        for (DWORD i = 0; i < loc::FIND_EXIT_SCAN; i++)
            if (a[r.uFindExit + i] == 0x8B && a[r.uFindExit + i + 1] == 0x40 && a[r.uFindExit + i + 2] == 0x28)
            {
                a[r.uFindExit + i + 2] = 0x2C;
                break;
            }
    });
    ExpectRefused(arrImage, uBase, "click path jumps elsewhere than ExecuteDialogInfo", [&](std::vector<BYTE> &a) {
        PutU32(a, r.uActivate + 20, GetU32(a, r.uActivate + 20) + 0x10);
    });
    ExpectRefused(arrImage, uBase, "RTTI name gCHUDViewDialog2 changed", [&](std::vector<BYTE> &a) {
        char const strName[] = ".?AVgCHUDViewDialog2@@";
        for (size_t i = 0; i + sizeof(strName) <= a.size(); i++)
            if (std::memcmp(a.data() + i, strName, sizeof(strName)) == 0)
                a[i + 5] = 'X';
    });
    ExpectRefused(arrImage, uBase, "ESC handler in two vtable slots (ambiguous)", [&](std::vector<BYTE> &a) {
        DWORD uSlot = r.uVtblView + r.uSlotSelectExit;
        PutU32(a, uSlot + 4, GetU32(a, uSlot));
    });
    ExpectRefused(arrImage, uBase, "click path in two vtable slots (ambiguous)", [&](std::vector<BYTE> &a) {
        DWORD uSlot = r.uVtblList + r.uSlotActivate;
        PutU32(a, uSlot - 4, GetU32(a, uSlot));
    });
    ExpectRefused(arrImage, uBase, "export ExecuteDialogInfo renamed", [&](std::vector<BYTE> &a) {
        char const strName[] = "?ExecuteDialogInfo@gCInfoManager_PS@@";
        for (size_t i = 0; i + sizeof(strName) <= a.size(); i++)
            if (std::memcmp(a.data() + i, strName, sizeof(strName) - 1) == 0)
                a[i + 1] = 'X';
    });

    std::printf("\n== %d FAIL ==\n", g_iFails);
    return g_iFails;
}
