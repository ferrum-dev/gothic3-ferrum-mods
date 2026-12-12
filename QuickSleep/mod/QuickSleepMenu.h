// Page "QuickSleep" in the in-game scripts menu (Script_ScriptsMenu.dll, F10). No SDK: shared with the unit test.
//
// The menu edits the three values below directly (SScriptMenuVar::pValue). The mod takes them over with
// ApplyMenuValues() each time a dialog menu is shown (the only moment the settings are used) and when "Save"
// is pressed, so every change works at once, without a restart.
//
// Why these types (the menu has no "choice from a list"):
//   SleepUntil - int field, the hour typed in (8, 12, 20 or 0). Four bools would need the menu to uncheck the
//                others, but the menu only writes values and the mod reads them at the next bed click: two boxes
//                would stay ticked on screen. An invalid hour falls back to 8 (logged), as in the ini.
//   BypassKey  - int 0/1/2 (Shift/Ctrl/Alt) with +/- buttons. The key type of the menu captures WM_KEYDOWN, but
//                Alt only sends WM_SYSKEYDOWN, and it would offer every other key too. Invalid -> Shift (0).
// Labels are plain ASCII: the menu uses only the embedded ImGui font ProggyClean (no Cyrillic glyphs).
#pragma once

#include "QuickSleepLogic.h"
#include "ScriptsMenuApi.h"

#include <cstdio>

#ifdef _WIN32
#include <windows.h>
#endif

namespace quicksleep
{

// Bypass key as shown in the menu: 0 = Shift, 1 = Ctrl, 2 = Alt.
inline bool IsValidMenuBypassIndex(int a_iIndex)
{
    return a_iIndex >= 0 && a_iIndex <= 2;
}

inline int BypassKeyToMenuIndex(int a_iKey)
{
    return a_iKey == EBypassKey_Ctrl ? 1 : a_iKey == EBypassKey_Alt ? 2 : 0;
}

inline int MenuIndexToBypassKey(int a_iIndex)
{
    return a_iIndex == 1 ? EBypassKey_Ctrl : a_iIndex == 2 ? EBypassKey_Alt : EBypassKey_Shift;
}

// Settings the mod uses (same values as read from Ini\QuickSleep.ini).
struct SSettings
{
    bool bEnabled;
    int iSleepUntil; // 8 / 12 / 20 / 0
    int iBypassKey;  // EBypassKey (virtual key code)
};

// Values the menu edits in place. bool must be 1 byte (menu type 0), int 4 bytes (menu type 1).
struct SMenuValues
{
    bool bEnabled;
    int iSleepUntil;
    int iBypassIndex;
};

inline SMenuValues MenuValuesFrom(SSettings const &a_Settings)
{
    SMenuValues v;
    v.bEnabled = a_Settings.bEnabled;
    v.iSleepUntil = a_Settings.iSleepUntil;
    v.iBypassIndex = BypassKeyToMenuIndex(a_Settings.iBypassKey);
    return v;
}

enum EMenuFix
{
    EMenuFix_None = 0,
    EMenuFix_SleepUntil = 1, // hour was not 8/12/20/0 -> 8
    EMenuFix_BypassKey = 2   // index was not 0/1/2 -> 0 (Shift)
};

// Takes over the menu values. Invalid values are corrected in a_rMenu too, so the menu then shows what is used.
// Returns a combination of EMenuFix.
inline int ApplyMenuValues(SMenuValues &a_rMenu, SSettings &a_rOut)
{
    int iFix = EMenuFix_None;
    if (!IsValidSleepHour(a_rMenu.iSleepUntil))
    {
        a_rMenu.iSleepUntil = 8;
        iFix |= EMenuFix_SleepUntil;
    }
    if (!IsValidMenuBypassIndex(a_rMenu.iBypassIndex))
    {
        a_rMenu.iBypassIndex = 0;
        iFix |= EMenuFix_BypassKey;
    }
    a_rOut.bEnabled = a_rMenu.bEnabled;
    a_rOut.iSleepUntil = a_rMenu.iSleepUntil;
    a_rOut.iBypassKey = MenuIndexToBypassKey(a_rMenu.iBypassIndex);
    return iFix;
}

inline bool SameSettings(SSettings const &a, SSettings const &b)
{
    return a.bEnabled == b.bEnabled && a.iSleepUntil == b.iSleepUntil && a.iBypassKey == b.iBypassKey;
}

enum
{
    EMenuVarCount = 3
};

// The menu page: labels, types and pointers into a_rValues (which must outlive the registration).
inline void FillMenuVars(SMenuValues &a_rValues, scriptsmenu::SScriptMenuVar (&a_arrVars)[EMenuVarCount])
{
    scriptsmenu::SScriptMenuVar const arrVars[EMenuVarCount] = {
        {"Enabled (one click on a bed sleeps)",scriptsmenu::EVarType_Bool, &a_rValues.bEnabled, 0.0f, 0.0f, 0.0f, nullptr},
        // step 0: plain number field (no +/- that would pass through invalid hours)
        {"Sleep until hour (8, 12, 20, 0)", scriptsmenu::EVarType_Int, &a_rValues.iSleepUntil, 0.0f, 20.0f, 0.0f,
         nullptr},
        {"Normal menu key (0 Shift 1 Ctrl 2 Alt)", scriptsmenu::EVarType_Int, &a_rValues.iBypassIndex, 0.0f, 2.0f,
         1.0f, nullptr},
    };
    for (int i = 0; i < EMenuVarCount; i++)
        a_arrVars[i] = arrVars[i];
}

#ifdef _WIN32
// "Save": writes the three keys of [Main]. WritePrivateProfileString only replaces the "key=value" lines, so the
// comments and other lines of the file stay. Returns false if any write failed (e.g. no Ini folder, read-only).
inline bool WriteSettingsToIni(char const *a_strPath, SSettings const &a_Settings)
{
    char strHour[16];
    std::snprintf(strHour, sizeof(strHour), "%d", a_Settings.iSleepUntil);
    bool bOk = ::WritePrivateProfileStringA("Main", "Enabled", a_Settings.bEnabled ? "true" : "false", a_strPath) != 0;
    bOk = ::WritePrivateProfileStringA("Main", "SleepUntil", strHour, a_strPath) != 0 && bOk;
    bOk = ::WritePrivateProfileStringA("Main", "BypassKey", BypassKeyName(a_Settings.iBypassKey), a_strPath) != 0 && bOk;
    return bOk;
}
#endif

} // namespace quicksleep
