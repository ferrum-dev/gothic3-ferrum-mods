// DialogHotkeysLogic.h - logic of Script_DialogHotkeys.dll without the SDK (shared with the unit test).
//
// Key rule (protects against accidental choices, e.g. a paid lesson that is row 1 in a teacher's submenu):
//   a key chooses a row only when it is RELEASED, and only if it was PRESSED while the same choice menu was
//   already on screen. A key held down while the NPC talks (or while skipping lines) does nothing when the menu
//   appears; it has to be released and pressed again.
#pragma once

#include <cstring>

#ifdef _MSC_VER
#define DH_STRICMP _stricmp
#else
#include <strings.h>
#define DH_STRICMP strcasecmp
#endif

namespace dialoghotkeys
{

inline char const *Safe(char const *a_str)
{
    return a_str ? a_str : "";
}

// Ini boolean: true/1/yes/on, false/0/no/off; anything else -> a_bDefault.
inline bool ParseBool(char const *a_strValue, bool a_bDefault)
{
    char const *s = Safe(a_strValue);
    if (!DH_STRICMP(s, "true") || !DH_STRICMP(s, "1") || !DH_STRICMP(s, "yes") || !DH_STRICMP(s, "on"))
        return true;
    if (!DH_STRICMP(s, "false") || !DH_STRICMP(s, "0") || !DH_STRICMP(s, "no") || !DH_STRICMP(s, "off"))
        return false;
    return a_bDefault;
}

struct SSettings
{
    bool bEnabled;
    bool bDigitKeys;  // 1..9 above the letters
    bool bNumpadKeys; // NUM 1..NUM 9
};

inline SSettings DefaultSettings()
{
    SSettings s = {true, true, true};
    return s;
}

inline bool SameSettings(SSettings const &a, SSettings const &b)
{
    return a.bEnabled == b.bEnabled && a.bDigitKeys == b.bDigitKeys && a.bNumpadKeys == b.bNumpadKeys;
}

// The 18 keys the mod watches: index 0..8 = "1".."9", 9..17 = "NUM 1".."NUM 9" (engine key names).
enum
{
    EKeyCount = 18,
    ERowsPerGroup = 9
};

inline char const *KeyName(int a_iKey)
{
    static char const *const s_arrNames[EKeyCount] = {"1",     "2",     "3",     "4",     "5",     "6",
                                                      "7",     "8",     "9",     "NUM 1", "NUM 2", "NUM 3",
                                                      "NUM 4", "NUM 5", "NUM 6", "NUM 7", "NUM 8", "NUM 9"};
    return a_iKey >= 0 && a_iKey < EKeyCount ? s_arrNames[a_iKey] : "?";
}

// Row (0-based, as on screen) a key chooses.
inline int RowOfKey(int a_iKey)
{
    return a_iKey % ERowsPerGroup;
}

inline bool IsNumpadKey(int a_iKey)
{
    return a_iKey >= ERowsPerGroup;
}

inline bool KeyEnabled(SSettings const &a_Settings, int a_iKey)
{
    if (!a_Settings.bEnabled || a_iKey < 0 || a_iKey >= EKeyCount)
        return false;
    return IsNumpadKey(a_iKey) ? a_Settings.bNumpadKeys : a_Settings.bDigitKeys;
}

// Press/release tracking of one key against the choice menu on screen.
// a_bMenuReady: the choice menu is on screen and accepts a choice now.
// a_uMenuId:    changes every time the game shows a menu (new menu = new id).
// Returns true exactly once, on the release that should choose the row.
struct SKeyState
{
    bool bDown;
    bool bArmed;
    unsigned uMenuId;

    bool Update(bool a_bDown, bool a_bMenuReady, unsigned a_uMenuId)
    {
        bool bFire = false;
        if (a_bDown && !bDown)
        {
            // pressed: counts only if the menu is already there
            bArmed = a_bMenuReady;
            uMenuId = a_uMenuId;
        }
        else if (a_bDown && bDown)
        {
            // held: the menu went away or was replaced -> this press is spent
            if (!a_bMenuReady || a_uMenuId != uMenuId)
                bArmed = false;
        }
        else if (!a_bDown && bDown)
        {
            bFire = bArmed && a_bMenuReady && a_uMenuId == uMenuId;
            bArmed = false;
        }
        bDown = a_bDown;
        return bFire;
    }
};

enum EChoice
{
    EChoice_Execute = 0,
    EChoice_NoSuchRow = 1 // fewer entries than the key number
};

inline EChoice DecideRow(int a_iRow, int a_iRowCount)
{
    return a_iRow >= 0 && a_iRow < a_iRowCount ? EChoice_Execute : EChoice_NoSuchRow;
}

} // namespace dialoghotkeys
