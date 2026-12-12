// Pure logic of Script_EscEndDialog.dll (no SDK, no game), shared with the offline unit test.
#pragma once

#include <cstring>

#ifdef _MSC_VER
#define EED_STRICMP _stricmp
#else
#include <strings.h>
#define EED_STRICMP strcasecmp
#endif

namespace escenddialog
{

// gEInfoCondType values of gCInfo_PS::ConditionType (Gothic 3 SDK, Game.dll CP 1.75.14).
enum ECondType
{
    ECondType_End = 51,          // "End" entry of the main choice menu (BPANKRATZ30)
    ECondType_Back = 52,         // "Back" entry of a submenu
    ECondType_BackPrevLevel = 53 // "Back" one level up
};

inline char const *Safe(char const *a_str)
{
    return a_str ? a_str : "";
}

// Boolean ini value: true/false (Union+ CheckBox style) or 1/0, yes/no, on/off. Anything else -> a_bDefault.
inline bool ParseBool(char const *a_strValue, bool a_bDefault)
{
    char const *s = Safe(a_strValue);
    if (!EED_STRICMP(s, "true") || !EED_STRICMP(s, "1") || !EED_STRICMP(s, "yes") || !EED_STRICMP(s, "on"))
        return true;
    if (!EED_STRICMP(s, "false") || !EED_STRICMP(s, "0") || !EED_STRICMP(s, "no") || !EED_STRICMP(s, "off"))
        return false;
    return a_bDefault;
}

// --- Exit hotkey (ExitHotkey=...). Names are the engine key names other script mods use in their ini files
// (eCKeyboard::GetKeyByName: "U", "F10", "SPACE", "CURSOR LEFT", "NUM 5", ...). In addition:
//   ESC / ESCAPE / empty      -> only the game's own ESC (behaviour of 1.0/1.1, no extra key is watched)
//   MOUSE MIDDLE, MOUSE WHEEL -> middle mouse button      MOUSE 4, MOUSE X1 -> first side button
//   MOUSE LEFT, MOUSE RIGHT   -> refused: the left click selects entries, the right one skips lines
//                                (DialogueSkipper); using them would break the dialogue.
enum EHotkeyKind
{
    EHotkey_Esc,     // no extra key
    EHotkey_Key,     // keyboard key, name resolved by the engine at start
    EHotkey_Mouse,   // mouse button, iMouseButton = eCInpShared::eEMouseOffset_Button0 + n
    EHotkey_Invalid  // not allowed: falls back to ESC only
};

struct SHotkey
{
    EHotkeyKind eKind = EHotkey_Esc;
    int iMouseButton = 0; // 0 = left, 1 = right, 2 = middle, 3 = X1
    char strName[32] = "ESC"; // normalised: trimmed, upper case, single spaces
};

inline SHotkey ParseHotkey(char const *a_strValue)
{
    SHotkey h;
    char strNorm[32];
    size_t n = 0;
    bool bSpace = false;
    for (char const *p = Safe(a_strValue); *p && n + 1 < sizeof(strNorm); p++)
    {
        char c = *p;
        if (c == ' ' || c == '\t')
        {
            bSpace = n > 0;
            continue;
        }
        if (c == ';')
            break; // trailing comment
        if (bSpace && n + 2 < sizeof(strNorm))
            strNorm[n++] = ' ';
        bSpace = false;
        strNorm[n++] = (c >= 'a' && c <= 'z') ? static_cast<char>(c - 'a' + 'A') : c;
    }
    strNorm[n] = 0;
    if (n == 0 || !std::strcmp(strNorm, "ESC") || !std::strcmp(strNorm, "ESCAPE"))
        return h;

    std::memcpy(h.strName, strNorm, n + 1);
    if (!std::strcmp(strNorm, "MOUSE MIDDLE") || !std::strcmp(strNorm, "MOUSE WHEEL") ||
        !std::strcmp(strNorm, "MOUSE 3"))
    {
        h.eKind = EHotkey_Mouse;
        h.iMouseButton = 2;
    }
    else if (!std::strcmp(strNorm, "MOUSE 4") || !std::strcmp(strNorm, "MOUSE X1"))
    {
        h.eKind = EHotkey_Mouse;
        h.iMouseButton = 3;
    }
    else if (!std::strncmp(strNorm, "MOUSE", 5))
        h.eKind = EHotkey_Invalid; // MOUSE LEFT / MOUSE RIGHT / unknown mouse names
    else
        h.eKind = EHotkey_Key;
    return h;
}

// Edge detection for the polled hotkey: the exit fires on release, like the game's own ESC.
// Returns true once per press-and-release, and never for a key that was already held when the dialogue opened.
struct SHotkeyEdge
{
    bool bWasDown = false;
    bool bArmed = false; // pressed while the dialogue menu was open
    bool Update(bool a_bDown, bool a_bDialogOpen)
    {
        bool bFire = false;
        if (a_bDown && !bWasDown)
            bArmed = a_bDialogOpen;
        else if (!a_bDown && bWasDown)
        {
            bFire = bArmed && a_bDialogOpen;
            bArmed = false;
        }
        if (!a_bDialogOpen)
            bArmed = false;
        bWasDown = a_bDown;
        return bFire;
    }
};

// GUI pages where the hotkey acts like ESC (values of gEGamePage, SDK GameEnum: Trade = 5, Dialog = 6).
// In the trade window ESC closes the trade (game behaviour), so the hotkey does the same there.
constexpr int GAME_PAGE_TRADE = 5;
constexpr int GAME_PAGE_DIALOG = 6;
inline bool IsHotkeyPage(int a_iPage)
{
    return a_iPage == GAME_PAGE_TRADE || a_iPage == GAME_PAGE_DIALOG;
}

// When another key is chosen, the real ESC must behave as without the mod (only highlight "End"); only the ESC
// the mod itself passes to the game for the hotkey may execute. The mod marks that ESC right before passing it;
// the ESC handler consumes the mark. The game calls the handler inside HandleMessage (seen in the log: same
// second), the time window only covers a delayed call.
struct SHotkeyPending
{
    unsigned uTick = 0; // 0 = nothing pending
    void Set(unsigned a_uNow)
    {
        uTick = a_uNow ? a_uNow : 1;
    }
    bool Consume(unsigned a_uNow, unsigned a_uWindowMs = 500)
    {
        if (!uTick)
            return false;
        bool bOk = a_uNow - uTick <= a_uWindowMs; // unsigned: also correct across the 49-day tick wrap
        uTick = 0;
        return bOk;
    }
};

// May an ESC (the wrapper of the game's ESC handler) execute End/Back?
//   no extra hotkey -> every ESC (behaviour of 1.0/1.1)
//   extra hotkey    -> only the ESC passed by the hotkey; the real ESC only highlights, as in the original game
inline bool EscMayExecute(bool a_bHotkeyActive, bool a_bFromHotkey)
{
    return !a_bHotkeyActive || a_bFromHotkey;
}

// Settings from Ini\EscEndDialog.ini, section [Main]. Defaults = behaviour of the tested internal v3.
struct SSettings
{
    bool bEnabled = true;      // false: the vtable slot is not patched at all (game as without the mod)
    bool bEscInSubmenu = true; // true: ESC in a submenu executes "Back"; false: ESC there only highlights it
    bool bSelfCheck = true;    // runtime conflict check at the first ESC
    SHotkey Hotkey;            // extra exit key (default: ESC only)
};

// a_strEnabled etc. = raw strings from the ini (nullptr or "" = key missing).
inline SSettings ParseSettings(char const *a_strEnabled, char const *a_strEscInSubmenu, char const *a_strSelfCheck,
                               char const *a_strExitHotkey = nullptr)
{
    SSettings s;
    s.bEnabled = ParseBool(a_strEnabled, s.bEnabled);
    s.bEscInSubmenu = ParseBool(a_strEscInSubmenu, s.bEscInSubmenu);
    s.bSelfCheck = ParseBool(a_strSelfCheck, s.bSelfCheck);
    s.Hotkey = ParseHotkey(a_strExitHotkey);
    return s;
}

inline bool IsSubmenuBack(int a_iCondType)
{
    return a_iCondType == ECondType_Back || a_iCondType == ECondType_BackPrevLevel;
}

// What the ESC wrapper does with the entry the game highlighted.
enum EAction
{
    EAction_Execute,     // run the entry like a mouse click
    EAction_NotExit,     // highlighted entry is not End/Back/BackPrevLevel (or none): do nothing
    EAction_SubmenuOff   // Back/BackPrevLevel, but EscInSubmenu=false: leave the highlight only
};

inline EAction Decide(int a_iCondType, bool a_bEscInSubmenu)
{
    if (a_iCondType == ECondType_End)
        return EAction_Execute;
    if (IsSubmenuBack(a_iCondType))
        return a_bEscInSubmenu ? EAction_Execute : EAction_SubmenuOff;
    return EAction_NotExit;
}

} // namespace escenddialog
