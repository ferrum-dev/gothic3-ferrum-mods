// Offline unit test for DialogHotkeysLogic.h. Exit code = number of failed checks.
// Scenarios follow DialogHotkeys_debug.log (diag run 2026-12-01): smith Skalveram, 3-entry menu, teacher submenu
// whose row 0 is a paid lesson.

#include "../mod/DialogHotkeysLogic.h"

#include <cstdio>

using namespace dialoghotkeys;

static int g_iFails = 0;

static void Check(bool a_bOk, char const *a_strWhat)
{
    if (!a_bOk)
        g_iFails++;
    std::printf("[%s] %s\n", a_bOk ? "PASS" : "FAIL", a_strWhat);
}

int main()
{
    // --- settings
    Check(ParseBool("true", false) && ParseBool("ON", false) && ParseBool("1", false), "ParseBool true forms");
    Check(!ParseBool("false", true) && !ParseBool("No", true) && !ParseBool("0", true), "ParseBool false forms");
    Check(ParseBool("garbage", true) && !ParseBool(nullptr, false), "ParseBool default for invalid/empty");
    SSettings d = DefaultSettings();
    Check(d.bEnabled && d.bDigitKeys && d.bNumpadKeys, "defaults: everything on");

    // --- keys
    Check(RowOfKey(0) == 0 && RowOfKey(8) == 8 && RowOfKey(9) == 0 && RowOfKey(17) == 8, "key -> row");
    Check(!std::strcmp(KeyName(0), "1") && !std::strcmp(KeyName(9), "NUM 1") && !std::strcmp(KeyName(17), "NUM 9"),
          "engine key names");
    SSettings s = {true, true, false};
    Check(KeyEnabled(s, 0) && !KeyEnabled(s, 9), "numpad off: digits only");
    s.bEnabled = false;
    Check(!KeyEnabled(s, 0), "Enabled=false: no key");
    Check(DecideRow(0, 3) == EChoice_Execute && DecideRow(2, 3) == EChoice_Execute, "rows 1..3 of 3 exist");
    Check(DecideRow(3, 3) == EChoice_NoSuchRow && DecideRow(6, 2) == EChoice_NoSuchRow,
          "key 4 in a 3-entry menu / NUM 7 in the 2-entry submenu: nothing");

    // --- press/release
    {
        SKeyState k = {};
        Check(!k.Update(true, true, 1), "press in menu 1: nothing yet");
        Check(!k.Update(true, true, 1), "held: nothing");
        Check(k.Update(false, true, 1), "release in the same menu: choose");
        Check(!k.Update(false, true, 1), "only once");
    }
    {
        SKeyState k = {};
        k.Update(true, false, 1); // held while the NPC talks
        Check(!k.Update(true, true, 2), "menu appears while held: nothing");
        Check(!k.Update(false, true, 2), "release after the menu appeared: nothing (pressed too early)");
        k.Update(true, true, 2);
        Check(k.Update(false, true, 2), "pressed again: choose");
    }
    {
        // Choosing "Teach" opens the teacher submenu (new menu id) while 1 is still held:
        // row 0 there is a paid lesson and must not be bought by the same press.
        SKeyState k = {};
        k.Update(true, true, 1);
        Check(!k.Update(true, true, 2), "menu replaced while held");
        Check(!k.Update(false, true, 2), "release in the submenu: no paid lesson");
    }
    {
        SKeyState k = {};
        k.Update(true, true, 1);
        k.Update(true, false, 1); // mouse click executed something, menu busy
        Check(!k.Update(false, true, 1), "menu went busy while held: nothing");
    }
    {
        SKeyState k = {};
        k.Update(true, true, 1);
        Check(!k.Update(false, false, 1), "released while the menu is busy: nothing");
    }

    std::printf("%d FAIL\n", g_iFails);
    return g_iFails;
}
