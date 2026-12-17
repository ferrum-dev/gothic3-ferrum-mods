// Engine-free part of Script_AutoLoad.dll: finding LoadGame in Game.dll's code, choosing the save, settings values
// and the per-frame "when to load" decision. Tested by tests\AutoLoadLogicTest.cpp.
#pragma once

#include <cstdint>
#include <cstring>

namespace autoload
{

// --- finding the functions in Game.dll -------------------------------------------------------------------------

// The code section as mapped at run time; uVa = address of pText[0] as the absolute operands in the code see it.
struct SCode
{
    uint8_t const *pText = nullptr;
    uint32_t uSize = 0;
    uint32_t uVa = 0;
};

enum EFind
{
    Find_Ok,
    Find_PushedTwice,
    Find_NoPush,
    Find_NoFunctionStart,
    Find_DifferentGetters,
    Find_NoGetter
};

struct SFound
{
    uint32_t uFunc = 0;   // offset of LoadGame in the code section
    uint32_t uGetter = 0; // address (VA) of the file manager getter
    uint32_t uOtherGetter = 0;
    int iCalls = 0;
};

inline uint32_t CallTarget(SCode const &a_Code, uint32_t a_uOffset)
{
    int32_t iRel;
    std::memcpy(&iRel, a_Code.pText + a_uOffset + 1, 4);
    return a_Code.uVa + a_uOffset + 5 + static_cast<uint32_t>(iRel);
}

// a_uString = address of the message LoadGame pushes. a_Skipped(offset) is called for calls of an unknown shape.
template <typename F> EFind FindLoadGame(SCode const &a_Code, uint32_t a_uString, SFound &a_Found, F a_Skipped)
{
    uint8_t const *t = a_Code.pText;
    // push imm32 of that string
    uint32_t uPush = 0;
    bool bPush = false;
    for (uint32_t i = 0; i + 5 <= a_Code.uSize; i++)
        if (t[i] == 0x68 && std::memcmp(t + i + 1, &a_uString, 4) == 0)
        {
            if (bPush)
                return Find_PushedTwice;
            bPush = true;
            uPush = i;
        }
    if (!bPush)
        return Find_NoPush;
    // Function start: nearest "push ebp; mov ebp, esp" right after int3/nop padding, at most 0x100 bytes back.
    uint32_t uFunc = 0;
    bool bFunc = false;
    for (uint32_t i = uPush; i > 0 && uPush - i < 0x100; i--)
        if (t[i] == 0x55 && t[i + 1] == 0x8B && t[i + 2] == 0xEC && (t[i - 1] == 0xCC || t[i - 1] == 0x90))
        {
            uFunc = i;
            bFunc = true;
            break;
        }
    if (!bFunc)
        return Find_NoFunctionStart;

    // Callers: "call GetFM; push eax; call LoadGame". All must name the same getter.
    bool bGetter = false;
    for (uint32_t i = 6; i + 5 <= a_Code.uSize; i++)
    {
        if (t[i] != 0xE8 || CallTarget(a_Code, i) != a_Code.uVa + uFunc)
            continue;
        a_Found.iCalls++;
        if (t[i - 1] != 0x50 || t[i - 6] != 0xE8)
        {
            a_Skipped(i);
            continue;
        }
        uint32_t uThis = CallTarget(a_Code, i - 6);
        if (bGetter && a_Found.uGetter != uThis)
        {
            a_Found.uOtherGetter = uThis;
            return Find_DifferentGetters;
        }
        a_Found.uGetter = uThis;
        bGetter = true;
    }
    if (!bGetter)
        return Find_NoGetter;
    a_Found.uFunc = uFunc;
    return Find_Ok;
}

// --- choosing the save ---------------------------------------------------------------------------------------

inline bool EndsWithI(char const *a_str, char const *a_strEnd)
{
    size_t n = std::strlen(a_str), m = std::strlen(a_strEnd);
    return n >= m && _stricmp(a_str + n - m, a_strEnd) == 0;
}

// *.g3sav* without the "...dat" data parts.
inline bool IsSaveHeader(char const *a_strFile, bool a_bDirectory)
{
    return !a_bDirectory && !EndsWithI(a_strFile, "dat");
}

inline void StripExtension(char *a_strName)
{
    char *pDot = std::strrchr(a_strName, '.');
    if (pDot)
        *pDot = 0;
}

// --- settings ------------------------------------------------------------------------------------------------

inline bool ParseEnabled(char const *a_str)
{
    return !(_stricmp(a_str, "false") == 0 || std::strcmp(a_str, "0") == 0 || _stricmp(a_str, "no") == 0);
}

int const Key_Shift = 0x10, Key_Ctrl = 0x11, Key_Alt = 0x12; // VK_SHIFT, VK_CONTROL, VK_MENU

inline int ParseBypassKey(char const *a_str)
{
    if (_stricmp(a_str, "Ctrl") == 0 || _stricmp(a_str, "Control") == 0)
        return Key_Ctrl;
    return _stricmp(a_str, "Alt") == 0 ? Key_Alt : Key_Shift;
}

inline int ClampDelayFrames(int a_i)
{
    return a_i < 1 ? 1 : a_i;
}

// --- when to load --------------------------------------------------------------------------------------------

int const MaxAttempts = 5;
int const RetryFrames = 60;
uint32_t const GiveUpFrame = 100000;

struct SState
{
    bool bDone = false;
    uint32_t uFrame = 0;
    int iMenuFrames = 0;
    uint32_t uNextTryFrame = 0; // after a refused LoadGame: wait until this frame
    int iAttempts = 0;
};

struct SStep
{
    int iDetachedAfter = 0; // the menu was detached again after this many frames
    bool bGaveUp = false;
    bool bAlreadyRunning = false;
    bool bLoad = false;
};

// One frame. a_GameRunning is only asked on the first frame with the menu attached.
template <typename F> SStep Step(SState &s, bool a_bAttached, int a_iDelayFrames, F a_GameRunning)
{
    SStep r;
    if (s.bDone)
        return r;
    s.uFrame++;
    if (!a_bAttached)
    {
        r.iDetachedAfter = s.iMenuFrames;
        s.iMenuFrames = 0;
        if (s.uFrame > GiveUpFrame)
            r.bGaveUp = s.bDone = true;
        return r;
    }
    if (s.iMenuFrames == 0 && a_GameRunning())
    {
        r.bAlreadyRunning = s.bDone = true;
        return r;
    }
    ++s.iMenuFrames;
    r.bLoad = s.iMenuFrames >= a_iDelayFrames && s.uFrame >= s.uNextTryFrame;
    return r;
}

// After a LoadGame call. A refusal changes nothing in the game, so it may be retried; an exception may not.
inline bool ScheduleRetry(SState &s, bool a_bOk, bool a_bException)
{
    if (a_bOk || a_bException || s.iAttempts >= MaxAttempts)
        return false;
    s.bDone = false;
    s.uNextTryFrame = s.uFrame + RetryFrames;
    return true;
}

} // namespace autoload
