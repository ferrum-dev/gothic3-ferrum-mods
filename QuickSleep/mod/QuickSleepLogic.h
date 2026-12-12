// Pure logic of Script_QuickSleep.dll (no SDK, no game), shared with the offline unit test.
#pragma once

#include <cstdlib>
#include <cstring>

#ifdef _MSC_VER
#define QS_STRICMP _stricmp
#else
#include <strings.h>
#define QS_STRICMP strcasecmp
#endif

namespace quicksleep
{

enum EBypassKey
{
    EBypassKey_Shift = 0x10, // VK_SHIFT
    EBypassKey_Ctrl = 0x11,  // VK_CONTROL
    EBypassKey_Alt = 0x12    // VK_MENU
};

inline char const *Safe(char const *a_str)
{
    return a_str ? a_str : "";
}

// Hours the game's sleep entries use as id1 of "Sleep player <hour>": 8 morning, 12 noon, 20 evening, 0 midnight.
inline bool IsValidSleepHour(int a_iHour)
{
    return a_iHour == 8 || a_iHour == 12 || a_iHour == 20 || a_iHour == 0;
}

// One script line of a gCInfo_PS: true for exactly "Sleep" / "player" / "<a_iHour>" (case-insensitive, whole number).
inline bool IsWantedSleepLine(char const *a_strCommand, char const *a_strEntity1, char const *a_strId1, int a_iHour)
{
    if (QS_STRICMP(Safe(a_strCommand), "Sleep") != 0 || QS_STRICMP(Safe(a_strEntity1), "player") != 0)
        return false;
    char const *strId = Safe(a_strId1);
    char *pEnd = nullptr;
    long iValue = std::strtol(strId, &pEnd, 10);
    return pEnd != strId && *pEnd == 0 && iValue == a_iHour;
}

// The entry must belong to the dialog partner (the bed object), not to the hero or an NPC.
inline bool IsOwnedByPartner(char const *a_strOwner, char const *a_strPartner)
{
    return *Safe(a_strPartner) != 0 && QS_STRICMP(Safe(a_strOwner), Safe(a_strPartner)) == 0;
}

// Boolean ini value: true/false (Union+ CheckBox style) or 1/0, yes/no, on/off. Anything else -> a_bDefault.
inline bool ParseBool(char const *a_strValue, bool a_bDefault)
{
    char const *s = Safe(a_strValue);
    if (!QS_STRICMP(s, "true") || !QS_STRICMP(s, "1") || !QS_STRICMP(s, "yes") || !QS_STRICMP(s, "on"))
        return true;
    if (!QS_STRICMP(s, "false") || !QS_STRICMP(s, "0") || !QS_STRICMP(s, "no") || !QS_STRICMP(s, "off"))
        return false;
    return a_bDefault;
}

// Whole-number ini value; a_iDefault if empty or not a number.
inline int ParseInt(char const *a_strValue, int a_iDefault)
{
    char const *s = Safe(a_strValue);
    char *pEnd = nullptr;
    long iValue = std::strtol(s, &pEnd, 10);
    return (pEnd != s && *pEnd == 0) ? static_cast<int>(iValue) : a_iDefault;
}

inline int ParseBypassKey(char const *a_strKey)
{
    char const *s = Safe(a_strKey);
    if (!QS_STRICMP(s, "Ctrl") || !QS_STRICMP(s, "Control"))
        return EBypassKey_Ctrl;
    if (!QS_STRICMP(s, "Alt"))
        return EBypassKey_Alt;
    return EBypassKey_Shift;
}

inline char const *BypassKeyName(int a_iKey)
{
    return a_iKey == EBypassKey_Ctrl ? "Ctrl" : a_iKey == EBypassKey_Alt ? "Alt" : "Shift";
}

// Decision taken when the menu is shown and a matching entry exists.
enum EDecision
{
    EDecision_Nothing,  // disabled, or already handled in this dialog session
    EDecision_Bypass,   // bypass key held: leave the normal menu
    EDecision_Execute   // schedule the entry for the next frame
};

inline EDecision Decide(bool a_bEnabled, bool a_bHandledThisSession, bool a_bBypassKeyDown)
{
    if (!a_bEnabled || a_bHandledThisSession)
        return EDecision_Nothing;
    return a_bBypassKeyDown ? EDecision_Bypass : EDecision_Execute;
}

} // namespace quicksleep
