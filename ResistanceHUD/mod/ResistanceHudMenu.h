// Page "ResistanceHUD" in the in-game scripts menu (Script_ScriptsMenu.dll, F10). No SDK: shared with the unit test.
// The menu edits SMenuValues in place; SyncMenu() takes them over on every paint, so changes show at once.
// Labels are ASCII: the menu font (ImGui ProggyClean) has no Cyrillic glyphs.
#pragma once

#include "ResistanceHudLogic.h"
#include "ScriptsMenuApi.h"

#ifdef _WIN32
#include <windows.h>
#endif

namespace reshud
{

struct SMenuValues
{
    bool bEnabled;
    bool bShowNormal;
    bool bFontBold;
    int iLanguage; // 0 ru, 1 en
    int iFontSize;
    int iOffsetY;
    int iShowMode; // 0 always, 1 hold key, 2 toggle with key
    int iShowKey;  // eCInpShared::eEKeyboardStateOffset (menu key type)
};

enum
{
    EMenuVarCount = 8
};

inline SMenuValues MenuValuesFrom(SSettings const &a_Settings)
{
    SMenuValues v;
    v.bEnabled = a_Settings.bEnabled;
    v.bShowNormal = a_Settings.bShowNormal;
    v.bFontBold = a_Settings.bFontBold;
    v.iLanguage = a_Settings.iLanguage;
    v.iFontSize = a_Settings.iFontSize;
    v.iOffsetY = a_Settings.iOffsetY;
    v.iShowMode = a_Settings.iShowMode;
    v.iShowKey = a_Settings.iShowKeyCode;
    return v;
}

// Takes the menu values over into the settings; out-of-range numbers are corrected in the menu too.
inline void SyncMenu(SMenuValues &a_rMenu, SSettings &a_rSettings)
{
    if (a_rMenu.iLanguage != ELanguage_Russian && a_rMenu.iLanguage != ELanguage_English)
        a_rMenu.iLanguage = ELanguage_Russian;
    a_rMenu.iFontSize = ClampFontSize(a_rMenu.iFontSize);
    a_rMenu.iOffsetY = ClampOffsetY(a_rMenu.iOffsetY);
    if (!IsValidShowMode(a_rMenu.iShowMode))
        a_rMenu.iShowMode = EShowMode_Always;
    if (a_rMenu.iShowKey <= 0) // capture cancelled / cleared: keep the previous key
        a_rMenu.iShowKey = a_rSettings.iShowKeyCode;
    a_rSettings.bEnabled = a_rMenu.bEnabled;
    a_rSettings.bShowNormal = a_rMenu.bShowNormal;
    a_rSettings.bFontBold = a_rMenu.bFontBold;
    a_rSettings.iLanguage = a_rMenu.iLanguage;
    a_rSettings.iFontSize = a_rMenu.iFontSize;
    a_rSettings.iOffsetY = a_rMenu.iOffsetY;
    a_rSettings.iShowMode = a_rMenu.iShowMode;
    a_rSettings.iShowKeyCode = a_rMenu.iShowKey;
}

inline void FillMenuVars(SMenuValues &a_rValues, scriptsmenu::SScriptMenuVar (&a_arrVars)[EMenuVarCount])
{
    scriptsmenu::SScriptMenuVar const arrVars[EMenuVarCount] = {
        {"Show resistances under enemy health", scriptsmenu::EVarType_Bool, &a_rValues.bEnabled, 0, 0, 0, nullptr},
        {"When (0 always, 1 hold key, 2 key toggles)", scriptsmenu::EVarType_Int, &a_rValues.iShowMode, 0, 2, 1, nullptr},
        {"Key", scriptsmenu::EVarType_Key, &a_rValues.iShowKey, 0, 0, 0, nullptr},
        {"Also list normal (x1) damage types", scriptsmenu::EVarType_Bool, &a_rValues.bShowNormal, 0, 0, 0, nullptr},
        {"Language (0 Russian, 1 English)", scriptsmenu::EVarType_Int, &a_rValues.iLanguage, 0, 1, 1, nullptr},
        {"Font size", scriptsmenu::EVarType_Int, &a_rValues.iFontSize, 8, 48, 1, nullptr},
        {"Bold font", scriptsmenu::EVarType_Bool, &a_rValues.bFontBold, 0, 0, 0, nullptr},
        {"Distance below the bar (pixels)", scriptsmenu::EVarType_Int, &a_rValues.iOffsetY, -100, 200, 1, nullptr},
    };
    for (int i = 0; i < EMenuVarCount; i++)
        a_arrVars[i] = arrVars[i];
}

#ifdef _WIN32
// "Save": rewrites only the key=value lines of [Main]; comments and FontName stay.
// a_strKeyName: engine name of s.iShowKeyCode (the mod gets it from eCKeyboard::GetKeyName).
inline bool WriteMenuSettingsToIni(char const *a_strPath, SSettings const &s, char const *a_strKeyName)
{
    char strSize[16], strOffset[16];
    std::snprintf(strSize, sizeof(strSize), "%d", s.iFontSize);
    std::snprintf(strOffset, sizeof(strOffset), "%d", s.iOffsetY);
    bool bOk = ::WritePrivateProfileStringA("Main", "Enabled", s.bEnabled ? "true" : "false", a_strPath) != 0;
    bOk = ::WritePrivateProfileStringA("Main", "ShowMode", ShowModeName(s.iShowMode), a_strPath) != 0 && bOk;
    if (a_strKeyName && *a_strKeyName)
        bOk = ::WritePrivateProfileStringA("Main", "ShowKey", a_strKeyName, a_strPath) != 0 && bOk;
    bOk = ::WritePrivateProfileStringA("Main", "ShowNormal", s.bShowNormal ? "true" : "false", a_strPath) != 0 && bOk;
    bOk = ::WritePrivateProfileStringA("Main", "Language", LanguageName(s.iLanguage), a_strPath) != 0 && bOk;
    bOk = ::WritePrivateProfileStringA("Main", "FontSize", strSize, a_strPath) != 0 && bOk;
    bOk = ::WritePrivateProfileStringA("Main", "FontBold", s.bFontBold ? "true" : "false", a_strPath) != 0 && bOk;
    bOk = ::WritePrivateProfileStringA("Main", "OffsetY", strOffset, a_strPath) != 0 && bOk;
    return bOk;
}
#endif

} // namespace reshud
