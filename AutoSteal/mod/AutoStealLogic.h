// Engine-free part of Script_AutoSteal.dll: finding QuickLoot's and TimeMultiplier's code by byte patterns and the
// "keep TimeMultiplier on" decision. Tested by tests\AutoStealLogicTest.cpp.
#pragma once

#include <windows.h>

#include <cstdint>
#include <cstring>

namespace autosteal
{

// A PE image laid out by RVA. uBase = the address its absolute operands refer to (at run time = pData).
struct Image
{
    uint8_t const *pData = nullptr;
    uint32_t uSize = 0;
    uint32_t uBase = 0;

    bool Contains(uint32_t a_uAddress) const
    {
        return a_uAddress >= uBase && a_uAddress - uBase < uSize;
    }

    // Calls a_Test(p, a_uLeft) at every byte of every executable section (a_uLeft = bytes left in it).
    template <typename F> void ForEachCodeByte(F a_Test) const
    {
        auto const *pDos = reinterpret_cast<IMAGE_DOS_HEADER const *>(pData);
        auto const *pNt = reinterpret_cast<IMAGE_NT_HEADERS32 const *>(pData + pDos->e_lfanew);
        IMAGE_SECTION_HEADER const *pSection = IMAGE_FIRST_SECTION(pNt);
        for (WORD s = 0; s < pNt->FileHeader.NumberOfSections; s++, pSection++)
        {
            if (!(pSection->Characteristics & IMAGE_SCN_MEM_EXECUTE))
                continue;
            uint8_t const *p = pData + pSection->VirtualAddress;
            uint32_t uLen = pSection->Misc.VirtualSize;
            for (uint32_t i = 0; i < uLen; i++)
                a_Test(p + i, uLen - i);
        }
    }

    uint32_t Rva(void const *a_p) const
    {
        return static_cast<uint32_t>(static_cast<uint8_t const *>(a_p) - pData);
    }
};

inline uint32_t ReadAddress(uint8_t const *a_p)
{
    uint32_t u;
    std::memcpy(&u, a_p, 4);
    return u;
}

// Results are addresses as the code sees them (VA); they are only valid when iMatches == 1.
struct Match
{
    uint32_t uAddress = 0;
    int iMatches = 0;
};

// Autoloot toggle (hotkey handler): 80 3D <flag> 00 | C6 05 <other> 01 | 0F 94 05 <flag>
inline Match FindToggle(Image const &a_Image)
{
    Match m;
    a_Image.ForEachCodeByte([&](uint8_t const *p, uint32_t a_uLeft) {
        if (a_uLeft < 21 || p[0] != 0x80 || p[1] != 0x3D || p[6] != 0x00 || p[7] != 0xC6 || p[8] != 0x05 ||
            p[13] != 0x01 || p[14] != 0x0F || p[15] != 0x94 || p[16] != 0x05)
            return;
        uint32_t uFlag = ReadAddress(p + 2);
        if (uFlag != ReadAddress(p + 17) || !a_Image.Contains(uFlag))
            return;
        m.uAddress = uFlag;
        m.iMatches++;
    });
    return m;
}

// Manual steal check (sleeping-NPC branch):
//   80 3D <steal> 00 | 74 xx | 68 <"Perk_MasterThief"> ... (up to 0x60 bytes)
//   83 F8 03 | 75 xx | 80 3D <combat> 00          ; AniState == Sneak, then "hero in combat"
struct StealFlags
{
    uint32_t uSteal = 0;
    uint32_t uCombat = 0;
    int iMatches = 0;
};

inline StealFlags FindStealFlags(Image const &a_Image)
{
    StealFlags r;
    a_Image.ForEachCodeByte([&](uint8_t const *p, uint32_t a_uLeft) {
        if (a_uLeft < 0x70 || p[0] != 0x80 || p[1] != 0x3D || p[6] != 0x00 || p[7] != 0x74 || p[9] != 0x68)
            return;
        uint32_t uSteal = ReadAddress(p + 2);
        uint32_t uString = ReadAddress(p + 10);
        if (!a_Image.Contains(uSteal) || !a_Image.Contains(uString) || !a_Image.Contains(uString + 16) ||
            std::memcmp(a_Image.pData + (uString - a_Image.uBase), "Perk_MasterThief", 17) != 0)
            return;
        for (uint32_t j = 14; j + 12 <= 0x70; j++)
        {
            uint8_t const *q = p + j;
            if (q[0] != 0x83 || q[1] != 0xF8 || q[2] != 0x03 || q[3] != 0x75 || q[5] != 0x80 || q[6] != 0x3D ||
                q[11] != 0x00)
                continue;
            uint32_t uCombat = ReadAddress(q + 7);
            if (!a_Image.Contains(uCombat))
                continue;
            r.uSteal = uSteal;
            r.uCombat = uCombat;
            r.iMatches++;
            break;
        }
    });
    return r;
}

// Autoloot function. It starts with
//   55 | 8B EC | 81 EC <frame> | 80 3D <combat> 00 | 53 56 57
// (push ebp; mov ebp, esp; sub esp, frame; cmp byte ptr [hero in combat], 0; push ebx/esi/edi). No other
// function starts with a check of the combat flag. uAddress = address of the function.
inline Match FindAutoLoot(Image const &a_Image, uint32_t a_uCombat)
{
    Match m;
    a_Image.ForEachCodeByte([&](uint8_t const *p, uint32_t a_uLeft) {
        if (a_uLeft < 19 || p[0] != 0x55 || p[1] != 0x8B || p[2] != 0xEC || p[3] != 0x81 || p[4] != 0xEC ||
            p[9] != 0x80 || p[10] != 0x3D || p[15] != 0x00 || p[16] != 0x53 || p[17] != 0x56 || p[18] != 0x57)
            return;
        if (ReadAddress(p + 11) != a_uCombat)
            return;
        m.uAddress = a_Image.uBase + a_Image.Rva(p);
        m.iMatches++;
    });
    return m;
}

// In TimeMultiplier's update:  A0 <on> | 84 C0 | 74 xx | 32 C0 | A2 <on>   (if (on) on = false)
// The update function is the nearest  55 8B EC 83 E4 F8  before it.
struct Update
{
    uint32_t uUpdate = 0; // address of the update function, 0 = not found
    uint32_t uFlag = 0;
    int iMatches = 0;
};

inline Update FindTimeMultiplierUpdate(Image const &a_Image)
{
    Update r;
    uint8_t const *pSwitchOff = nullptr;
    a_Image.ForEachCodeByte([&](uint8_t const *p, uint32_t a_uLeft) {
        if (a_uLeft < 16 || p[0] != 0xA0 || p[5] != 0x84 || p[6] != 0xC0 || p[7] != 0x74 || p[9] != 0x32 ||
            p[10] != 0xC0 || p[11] != 0xA2)
            return;
        uint32_t u = ReadAddress(p + 1);
        if (u != ReadAddress(p + 12) || !a_Image.Contains(u))
            return;
        pSwitchOff = p;
        r.uFlag = u;
        r.iMatches++;
    });
    if (r.iMatches == 1)
        for (uint8_t const *q = pSwitchOff; q > pSwitchOff - 0x400 && q >= a_Image.pData; q--)
            if (q[0] == 0x55 && q[1] == 0x8B && q[2] == 0xEC && q[3] == 0x83 && q[4] == 0xE4 && q[5] == 0xF8)
            {
                r.uUpdate = a_Image.uBase + a_Image.Rva(q);
                break;
            }
    return r;
}

// --- small decisions -----------------------------------------------------------------------------------------

inline bool IsTrue(char const *a_str)
{
    return _stricmp(a_str, "true") == 0 || std::strcmp(a_str, "1") == 0;
}

inline bool IsSleepTask(char const *a_strTask)
{
    return a_strTask && (_stricmp(a_strTask, "ZS_Sleep") == 0 || _stricmp(a_strTask, "ZS_MagicSleep") == 0);
}

inline bool CanRob(bool a_bSteal, bool a_bCombat, bool a_bSneak, bool a_bPerk)
{
    return a_bSteal && !a_bCombat && a_bSneak && a_bPerk;
}

// Process that owns a window (0 = no window or unknown).
inline uint32_t WindowProcessId(HWND a_hWnd)
{
    DWORD uPid = 0;
    if (a_hWnd)
        ::GetWindowThreadProcessId(a_hWnd, &uPid);
    return uPid;
}

// Debug hotkey (F11): only while the game's own window is in front. 1.0.1 also reacted to F11 pressed in another
// program (its check "a foreground window exists" was always true).
inline bool HotkeyForUs(bool a_bKeyDown, uint32_t a_uForegroundPid, uint32_t a_uOwnPid)
{
    return a_bKeyDown && a_uForegroundPid != 0 && a_uForegroundPid == a_uOwnPid;
}

// --- keeping TimeMultiplier on -------------------------------------------------------------------------------

uint32_t const ROB_GRACE = 3000; // ms

struct GameState
{
    bool bMenu = false, bPage = false, bInfo = false;
};

enum ERestore
{
    Restore_Nothing,
    Restore_TurnedOffWillRestore,
    Restore_TurnedOffStays,
    Restore_PlayerSwitchedOn,
    Restore_MenuStaysOff,
    Restore_SwitchBackOn // the caller sets the flag
};

// After one run of TimeMultiplier's update: a_bBefore / a_bAfter = its flag before and after. a_GetState is only
// asked when needed.
template <typename F>
ERestore DecideRestore(bool &a_bPending, bool a_bBefore, bool a_bAfter, uint32_t a_uNow, uint32_t a_uLastRob,
                       F a_GetState)
{
    if (a_bBefore && !a_bAfter)
    {
        GameState State = a_GetState();
        bool bRobbing = a_uLastRob != 0 && a_uNow - a_uLastRob < ROB_GRACE;
        a_bPending = !State.bMenu && (State.bInfo || bRobbing);
        return a_bPending ? Restore_TurnedOffWillRestore : Restore_TurnedOffStays;
    }
    if (!a_bPending)
        return Restore_Nothing;
    if (a_bAfter)
    {
        a_bPending = false; // switched on with F meanwhile
        return Restore_PlayerSwitchedOn;
    }
    GameState State = a_GetState();
    if (State.bMenu)
    {
        a_bPending = false;
        return Restore_MenuStaysOff;
    }
    if (State.bInfo || State.bPage)
        return Restore_Nothing;
    a_bPending = false;
    return Restore_SwitchBackOn;
}

} // namespace autosteal
