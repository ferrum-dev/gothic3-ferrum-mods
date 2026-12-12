// Offline unit test for the settings and decision logic of Script_EscEndDialog.dll (EscEndDialogLogic.h).
// Test data = condition types seen in EscEndDialog.log (BPANKRATZ30 = 51 End, SKALVERAM31047 = 52 Back).
// Exit code = number of failed checks.

#include "../mod/EscEndDialogLogic.h"
#include "../mod/ScriptsMenuApi.h"

#include <cstdio>

using namespace escenddialog;

static int g_iFails = 0;
static int g_iChecks = 0;

static void Check(bool a_bOk, char const *a_strWhat)
{
    g_iChecks++;
    if (!a_bOk)
        g_iFails++;
    std::printf("[%s] %s\n", a_bOk ? "PASS" : "FAIL", a_strWhat);
}

int main()
{
    // --- ini values (Union+ CheckBox writes true/false)
    Check(ParseBool("true", false) && ParseBool("TRUE", false) && ParseBool("1", false) && ParseBool("on", false),
          "true/TRUE/1/on -> true");
    Check(!ParseBool("false", true) && !ParseBool("False", true) && !ParseBool("0", true) && !ParseBool("no", true),
          "false/False/0/no -> false");
    Check(ParseBool("", true) && !ParseBool("", false), "empty (key missing) -> default");
    Check(ParseBool(nullptr, true) && ParseBool("maybe", true) && !ParseBool("2", false), "null/unknown -> default");

    // --- whole settings: no file = behaviour of internal v3
    SSettings s = ParseSettings(nullptr, nullptr, nullptr);
    Check(s.bEnabled && s.bEscInSubmenu && s.bSelfCheck, "no ini -> Enabled, EscInSubmenu, SelfCheck all true (v3)");
    s = ParseSettings("", "", "");
    Check(s.bEnabled && s.bEscInSubmenu && s.bSelfCheck, "empty keys -> defaults");
    s = ParseSettings("false", "true", "true");
    Check(!s.bEnabled && s.bEscInSubmenu && s.bSelfCheck, "Enabled=false only switches Enabled");
    s = ParseSettings("true", "false", "true");
    Check(s.bEnabled && !s.bEscInSubmenu && s.bSelfCheck, "EscInSubmenu=false only switches EscInSubmenu");
    s = ParseSettings("true", "true", "false");
    Check(s.bEnabled && s.bEscInSubmenu && !s.bSelfCheck, "SelfCheck=false only switches SelfCheck");
    s = ParseSettings("garbage", "garbage", "garbage");
    Check(s.bEnabled && s.bEscInSubmenu && s.bSelfCheck, "invalid values -> defaults, not off");

    // --- decision, defaults (EscInSubmenu=true): exactly the v3 behaviour
    Check(Decide(51, true) == EAction_Execute, "End (51, BPANKRATZ30) -> execute");
    Check(Decide(52, true) == EAction_Execute, "Back (52, SKALVERAM31047) -> execute");
    Check(Decide(53, true) == EAction_Execute, "BackPrevLevel (53) -> execute");
    Check(Decide(-1, true) == EAction_NotExit, "no entry (-1) -> nothing");
    Check(Decide(0, true) == EAction_NotExit && Decide(50, true) == EAction_NotExit && Decide(54, true) == EAction_NotExit,
          "other types 0/50/54 -> nothing");

    // --- EscInSubmenu=false: main menu still ends, submenu only highlights
    Check(Decide(51, false) == EAction_Execute, "EscInSubmenu=false: End still executes");
    Check(Decide(52, false) == EAction_SubmenuOff, "EscInSubmenu=false: Back only highlighted");
    Check(Decide(53, false) == EAction_SubmenuOff, "EscInSubmenu=false: BackPrevLevel only highlighted");
    Check(Decide(7, false) == EAction_NotExit, "EscInSubmenu=false: other type -> nothing");

    Check(!IsSubmenuBack(51) && IsSubmenuBack(52) && IsSubmenuBack(53), "IsSubmenuBack: 52/53 yes, 51 no");

    // --- exit hotkey
    s = ParseSettings(nullptr, nullptr, nullptr);
    Check(s.Hotkey.eKind == EHotkey_Esc, "no ini -> ExitHotkey = ESC only (behaviour of 1.1.0)");
    Check(ParseHotkey("").eKind == EHotkey_Esc && ParseHotkey("ESC").eKind == EHotkey_Esc &&
              ParseHotkey(" escape ").eKind == EHotkey_Esc,
          "empty / ESC / escape -> ESC only");
    SHotkey h = ParseHotkey("space");
    Check(h.eKind == EHotkey_Key && !std::strcmp(h.strName, "SPACE"), "space -> key SPACE (upper case)");
    h = ParseHotkey("  cursor   left ");
    Check(h.eKind == EHotkey_Key && !std::strcmp(h.strName, "CURSOR LEFT"), "spaces trimmed and collapsed");
    h = ParseHotkey("BACKSPACE ; comment");
    Check(h.eKind == EHotkey_Key && !std::strcmp(h.strName, "BACKSPACE"), "trailing ; comment ignored");
    h = ParseHotkey("Mouse Middle");
    Check(h.eKind == EHotkey_Mouse && h.iMouseButton == 2, "MOUSE MIDDLE -> mouse button 2");
    Check(ParseHotkey("MOUSE WHEEL").iMouseButton == 2 && ParseHotkey("MOUSE 4").iMouseButton == 3 &&
              ParseHotkey("MOUSE X1").eKind == EHotkey_Mouse,
          "MOUSE WHEEL / MOUSE 4 / MOUSE X1");
    Check(ParseHotkey("MOUSE LEFT").eKind == EHotkey_Invalid && ParseHotkey("MOUSE RIGHT").eKind == EHotkey_Invalid,
          "MOUSE LEFT / RIGHT refused (select / DialogueSkipper)");
    s = ParseSettings("true", "true", "true", "E");
    Check(s.Hotkey.eKind == EHotkey_Key && !std::strcmp(s.Hotkey.strName, "E") && s.bEnabled && s.bEscInSubmenu,
          "ExitHotkey=E only switches the hotkey");
    h = ParseHotkey("A_VERY_LONG_KEY_NAME_THAT_DOES_NOT_FIT_IN_32_CHARS");
    Check(h.eKind == EHotkey_Key && std::strlen(h.strName) < sizeof(h.strName), "too long name is cut, no overflow");

    // --- edge detection: fires once on release, only if pressed and released with the dialogue open
    {
        SHotkeyEdge e;
        bool b1 = e.Update(true, true), b2 = e.Update(true, true), b3 = e.Update(false, true),
             b4 = e.Update(false, true);
        Check(!b1 && !b2 && b3 && !b4, "press + hold + release in dialogue -> fires once on release");
    }
    {
        SHotkeyEdge e;
        e.Update(true, false);                                   // held before the dialogue opened
        bool b = e.Update(true, true);                           // dialogue opens, still held
        b = e.Update(false, true) || b;                          // released in dialogue
        Check(!b, "key held before the dialogue opened -> no exit");
    }
    {
        SHotkeyEdge e;
        e.Update(true, true);
        bool b = e.Update(true, false);                          // dialogue closed while held
        b = e.Update(false, false) || b;
        Check(!b, "dialogue closed while key held -> no exit");
    }
    {
        SHotkeyEdge e;
        bool b = e.Update(false, true);
        b = e.Update(false, true) || b;
        Check(!b, "key never pressed -> nothing");
    }

    // --- which pages, and may the real ESC execute
    Check(IsHotkeyPage(6) && IsHotkeyPage(5), "dialogue (6) and trade (5) pages -> hotkey acts like ESC");
    Check(!IsHotkeyPage(0) && !IsHotkeyPage(7) && !IsHotkeyPage(-1), "inventory / loot / none -> hotkey ignored");
    Check(EscMayExecute(false, false) && EscMayExecute(false, true), "no extra hotkey -> every ESC executes (1.1.0)");
    Check(!EscMayExecute(true, false), "extra hotkey set -> real ESC only highlights (as without the mod)");
    Check(EscMayExecute(true, true), "extra hotkey set -> ESC passed by the hotkey executes");
    {
        SHotkeyPending p;
        Check(!p.Consume(1000), "nothing pending -> real ESC");
        p.Set(1000);
        Check(p.Consume(1000), "pending, handler called at once (inside HandleMessage) -> from hotkey");
        Check(!p.Consume(1000), "mark is used once: the next ESC is a real ESC again");
        p.Set(1000);
        Check(p.Consume(1400), "pending, handler called 400 ms later -> still from hotkey");
        p.Set(1000);
        Check(!p.Consume(2000), "pending, but 1 s later -> real ESC (mark expired)");
        p.Set(0xFFFFFF00u);
        Check(p.Consume(0x00000050u), "tick counter wrap-around handled");
        p.Set(0);
        Check(p.Consume(100), "Set(0) still marks (tick 0 is not 'nothing')");
    }

    // --- layout of the Script_ScriptsMenu.dll interface (reconstructed from TimeMultiplier: 4 vars in 0x70 bytes)
    Check(sizeof(scriptsmenu::SScriptMenuVar) == 0x1C && sizeof(scriptsmenu::SScriptMenu) == 0x10,
          "ScriptsMenu structs: var 0x1C bytes, menu 0x10 bytes (x86)");

    std::printf("\n== %d checks, %d FAIL ==\n", g_iChecks, g_iFails);
    return g_iFails;
}
