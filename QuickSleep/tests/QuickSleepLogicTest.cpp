// Offline unit test for the logic of Script_QuickSleep.dll: bed menu recognition (QuickSleepLogic.h) and the
// page in the F10 scripts menu (QuickSleepMenu.h: structure layout, value checks, saving to the ini).
// Test data = real script lines logged by the diagnostic build diag\Script_QuickSleepDiag (bed G3_Object_Interact_Bed_01, CP 1.75.14).
// Exit code = number of failed checks.

#include "../mod/QuickSleepLogic.h"
#include "../mod/QuickSleepMenu.h"

#include <cstddef>
#include <cstdio>
#include <cstring>
#include <string>

using namespace quicksleep;

static int g_iFails = 0;
static int g_iChecks = 0;

static void Check(bool a_bOk, char const *a_strWhat)
{
    g_iChecks++;
    if (!a_bOk)
    {
        g_iFails++;
        std::printf("[FAIL] %s\n", a_strWhat);
    }
    else
        std::printf("[PASS] %s\n", a_strWhat);
}

int main()
{
    // --- the four bed entries as logged by the diagnostic DLL
    Check(IsWantedSleepLine("Sleep", "player", "8", 8), "FILLERX293 'Sleep player 8' matches SleepUntil=8");
    Check(!IsWantedSleepLine("Sleep", "player", "12", 8), "FILLERX294 'Sleep player 12' does not match 8");
    Check(!IsWantedSleepLine("Sleep", "player", "20", 8), "FILLERX295 'Sleep player 20' does not match 8");
    Check(!IsWantedSleepLine("Sleep", "player", "0", 8), "FILLERX296 'Sleep player 0' does not match 8");
    Check(IsWantedSleepLine("Sleep", "player", "0", 0), "'Sleep player 0' matches SleepUntil=0 (midnight)");
    Check(IsWantedSleepLine("sleep", "Player", "12", 12), "case-insensitive command/entity");

    // --- lines that must never trigger
    Check(!IsWantedSleepLine("Description", "", "", 8), "Description line ignored");
    Check(!IsWantedSleepLine("Sleep", "npc", "8", 8), "'Sleep npc 8' (an NPC sleeping) ignored");
    Check(!IsWantedSleepLine("Sleep", "player", "", 8), "empty hour ignored");
    Check(!IsWantedSleepLine("Sleep", "player", "8h", 8), "non-numeric hour '8h' ignored");
    Check(!IsWantedSleepLine("Sleep", "player", "18", 8), "'18' is not '8'");
    Check(!IsWantedSleepLine("SleepGround", "player", "8", 8), "other command 'SleepGround' ignored");
    Check(!IsWantedSleepLine(nullptr, nullptr, nullptr, 8), "null strings are safe");
    Check(!IsWantedSleepLine("Say", "player", "", 8), "Say line ignored");
    Check(!IsWantedSleepLine("Pickpocket", "player", "npc", 8), "Pickpocket line ignored");

    // --- ownership: only entries of the bed object itself
    Check(IsOwnedByPartner("G3_Object_Interact_Bed_01", "G3_Object_Interact_Bed_01"), "bed entry owned by the bed");
    Check(!IsOwnedByPartner("PC_Hero", "G3_Object_Interact_Bed_01"), "'End' entry (owner PC_Hero) is not a bed entry");
    Check(!IsOwnedByPartner("Connor", "G3_Object_Interact_Bed_01"), "NPC-owned entry rejected");
    Check(!IsOwnedByPartner("", ""), "empty partner name never matches");
    Check(!IsOwnedByPartner(nullptr, nullptr), "null owner/partner safe");

    // --- settings
    Check(IsValidSleepHour(8) && IsValidSleepHour(12) && IsValidSleepHour(20) && IsValidSleepHour(0),
          "8/12/20/0 are valid SleepUntil values");
    Check(!IsValidSleepHour(7) && !IsValidSleepHour(24) && !IsValidSleepHour(-1), "7/24/-1 rejected");
    Check(ParseBypassKey("Shift") == EBypassKey_Shift, "BypassKey=Shift");
    Check(ParseBypassKey("ctrl") == EBypassKey_Ctrl && ParseBypassKey("Control") == EBypassKey_Ctrl, "BypassKey=Ctrl");
    Check(ParseBypassKey("ALT") == EBypassKey_Alt, "BypassKey=Alt");
    Check(ParseBypassKey("nonsense") == EBypassKey_Shift && ParseBypassKey(nullptr) == EBypassKey_Shift,
          "unknown BypassKey falls back to Shift");

    // --- Ini\QuickSleep.ini values (Union+ CheckBox writes true/false)
    Check(ParseBool("true", false) && ParseBool("TRUE", false) && ParseBool("1", false), "Enabled=true/TRUE/1 -> on");
    Check(!ParseBool("false", true) && !ParseBool("0", true) && !ParseBool("off", true), "Enabled=false/0/off -> off");
    Check(ParseBool("", true) && !ParseBool("maybe", false) && ParseBool(nullptr, true), "unknown -> default");
    Check(ParseInt("8", -1) == 8 && ParseInt("0", -1) == 0 && ParseInt("20", -1) == 20, "SleepUntil 8/0/20 parsed");
    Check(ParseInt("", -1) == -1 && ParseInt("8 ", -1) == -1 && ParseInt("abc", -1) == -1, "bad SleepUntil -> default");

    // --- decision
    Check(Decide(true, false, false) == EDecision_Execute, "enabled, first menu, no key -> execute");
    Check(Decide(true, false, true) == EDecision_Bypass, "Shift held -> normal menu");
    Check(Decide(true, true, false) == EDecision_Nothing, "second menu in the same session -> nothing (no loop)");
    Check(Decide(false, false, false) == EDecision_Nothing, "Enabled=0 -> nothing");

    // ===== in-game scripts menu (F10), QuickSleepMenu.h =====
    // --- layout of the menu structures (must match Script_ScriptsMenu.dll, 32-bit)
    Check(sizeof(scriptsmenu::SScriptMenuVar) == 0x1C, "SScriptMenuVar is 0x1C bytes");
    Check(sizeof(scriptsmenu::SScriptMenu) == 0x10, "SScriptMenu is 0x10 bytes");
    Check(offsetof(scriptsmenu::SScriptMenuVar, iType) == 0x04 && offsetof(scriptsmenu::SScriptMenuVar, pValue) == 0x08 &&
              offsetof(scriptsmenu::SScriptMenuVar, fMin) == 0x0C && offsetof(scriptsmenu::SScriptMenuVar, fStep) == 0x14 &&
              offsetof(scriptsmenu::SScriptMenuVar, pGroup) == 0x18,
          "SScriptMenuVar field offsets 4/8/C/14/18");
    Check(offsetof(scriptsmenu::SScriptMenu, pfnSave) == 0x04 && offsetof(scriptsmenu::SScriptMenu, pVars) == 0x08 &&
              offsetof(scriptsmenu::SScriptMenu, iVarCount) == 0x0C,
          "SScriptMenu field offsets 4/8/C");
    Check(sizeof(bool) == 1 && sizeof(int) == 4, "menu bool is 1 byte, int 4 bytes");

    // --- the page
    {
        SSettings s = {true, 8, EBypassKey_Shift};
        SMenuValues v = MenuValuesFrom(s);
        scriptsmenu::SScriptMenuVar arrVars[EMenuVarCount];
        FillMenuVars(v, arrVars);
        Check(arrVars[0].iType == scriptsmenu::EVarType_Bool && arrVars[0].pValue == &v.bEnabled, "var 0: Enabled, bool");
        Check(arrVars[1].iType == scriptsmenu::EVarType_Int && arrVars[1].pValue == &v.iSleepUntil,
              "var 1: SleepUntil, int");
        Check(arrVars[2].iType == scriptsmenu::EVarType_Int && arrVars[2].pValue == &v.iBypassIndex,
              "var 2: bypass key, int");
        Check(arrVars[1].fStep == 0.0f && arrVars[2].fStep == 1.0f, "steps: hour typed (0), bypass +/-1");
        bool bAscii = true;
        for (int i = 0; i < EMenuVarCount; i++)
        {
            if (!arrVars[i].pLabel || !*arrVars[i].pLabel || std::strlen(arrVars[i].pLabel) > 60)
                bAscii = false;
            for (char const *p = arrVars[i].pLabel; p && *p; p++)
                if (static_cast<unsigned char>(*p) < 0x20 || static_cast<unsigned char>(*p) > 0x7E)
                    bAscii = false;
            if (arrVars[i].pGroup)
                bAscii = false;
        }
        Check(bAscii, "labels: short printable ASCII (ImGui ProggyClean has no Cyrillic), no group");
        Check(v.bEnabled && v.iSleepUntil == 8 && v.iBypassIndex == 0, "menu starts with the ini values");
    }

    // --- bypass key <-> menu index
    Check(BypassKeyToMenuIndex(EBypassKey_Shift) == 0 && BypassKeyToMenuIndex(EBypassKey_Ctrl) == 1 &&
              BypassKeyToMenuIndex(EBypassKey_Alt) == 2,
          "Shift/Ctrl/Alt -> 0/1/2");
    Check(MenuIndexToBypassKey(0) == EBypassKey_Shift && MenuIndexToBypassKey(1) == EBypassKey_Ctrl &&
              MenuIndexToBypassKey(2) == EBypassKey_Alt,
          "0/1/2 -> Shift/Ctrl/Alt");
    Check(!IsValidMenuBypassIndex(-1) && !IsValidMenuBypassIndex(3), "bypass index -1/3 invalid");

    // --- values typed in the menu
    {
        SSettings out = {};
        SMenuValues v = {false, 12, 2};
        Check(ApplyMenuValues(v, out) == EMenuFix_None && !out.bEnabled && out.iSleepUntil == 12 &&
                  out.iBypassKey == EBypassKey_Alt,
              "valid menu values taken over (off, 12, Alt)");
        int arrHours[] = {8, 12, 20, 0};
        bool bAll = true;
        for (int h : arrHours)
        {
            SMenuValues w = {true, h, 0};
            bAll = bAll && ApplyMenuValues(w, out) == EMenuFix_None && out.iSleepUntil == h;
        }
        Check(bAll, "hours 8/12/20/0 accepted");
        SMenuValues w = {true, 7, 0};
        Check(ApplyMenuValues(w, out) == EMenuFix_SleepUntil && out.iSleepUntil == 8 && w.iSleepUntil == 8,
              "hour 7 -> 8, menu field corrected");
        w = {true, 24, 1};
        Check(ApplyMenuValues(w, out) == EMenuFix_SleepUntil && out.iSleepUntil == 8 && out.iBypassKey == EBypassKey_Ctrl,
              "hour 24 -> 8, bypass key kept");
        w = {true, 1, 0}; // typing 12 passes 1 first; values are only used at the next bed click
        Check(ApplyMenuValues(w, out) == EMenuFix_SleepUntil && out.iSleepUntil == 8, "hour 1 (half-typed 12) -> 8");
        w = {true, 20, 3};
        Check(ApplyMenuValues(w, out) == EMenuFix_BypassKey && out.iBypassKey == EBypassKey_Shift && w.iBypassIndex == 0 &&
                  out.iSleepUntil == 20,
              "bypass index 3 -> Shift, hour kept");
        w = {true, -5, -1};
        Check(ApplyMenuValues(w, out) == (EMenuFix_SleepUntil | EMenuFix_BypassKey) && out.iSleepUntil == 8 &&
                  out.iBypassKey == EBypassKey_Shift,
              "both invalid -> 8 and Shift");
        SSettings a = {true, 8, EBypassKey_Shift};
        SSettings b = a;
        Check(SameSettings(a, b), "SameSettings: equal");
        b.iBypassKey = EBypassKey_Alt;
        Check(!SameSettings(a, b), "SameSettings: bypass key differs");
    }

    // --- "Save": WritePrivateProfileString keeps the comments of Ini\QuickSleep.ini (file next to the test exe)
    {
        char strPath[MAX_PATH] = "";
        DWORD n = ::GetModuleFileNameA(nullptr, strPath, MAX_PATH);
        char *pSlash = n ? std::strrchr(strPath, '\\') : nullptr;
        if (pSlash)
            std::strcpy(pSlash + 1, "QuickSleep_SaveTest.ini");
        char const *strSample = "[Main]\r\nEnabled=true\r\n; One click on a bed sleeps right away\r\n; boolean, true\r\n\r\n"
                                "SleepUntil=8\r\n; Bed entry to choose: 8 / 12 / 20 / 0\r\n; number, 8\r\n\r\n"
                                "BypassKey=Shift\r\n; Hold this key: Shift, Ctrl or Alt\r\n; string, Shift\r\n";
        FILE *f = pSlash ? std::fopen(strPath, "wb") : nullptr;
        bool bWritten = f != nullptr;
        if (f)
        {
            std::fputs(strSample, f);
            std::fclose(f);
        }
        SSettings s = {false, 20, EBypassKey_Ctrl};
        Check(bWritten && WriteSettingsToIni(strPath, s), "save: WriteSettingsToIni succeeded");
        char strValue[64];
        ::GetPrivateProfileStringA("Main", "Enabled", "", strValue, sizeof(strValue), strPath);
        bool bEnabledOk = std::strcmp(strValue, "false") == 0 && !ParseBool(strValue, true);
        ::GetPrivateProfileStringA("Main", "SleepUntil", "", strValue, sizeof(strValue), strPath);
        bool bHourOk = ParseInt(strValue, -1) == 20;
        ::GetPrivateProfileStringA("Main", "BypassKey", "", strValue, sizeof(strValue), strPath);
        bool bKeyOk = std::strcmp(strValue, "Ctrl") == 0 && ParseBypassKey(strValue) == EBypassKey_Ctrl;
        Check(bEnabledOk && bHourOk && bKeyOk, "save: values read back (false, 20, Ctrl)");
        std::string strText;
        if ((f = std::fopen(strPath, "rb")) != nullptr)
        {
            char buf[512];
            size_t k;
            while ((k = std::fread(buf, 1, sizeof(buf), f)) > 0)
                strText.append(buf, k);
            std::fclose(f);
        }
        int iComments = 0;
        for (size_t p = strText.find("\n;"); p != std::string::npos; p = strText.find("\n;", p + 1))
            iComments++;
        Check(iComments == 6 && strText.find("; Hold this key: Shift, Ctrl or Alt") != std::string::npos,
              "save: all 6 comment lines kept");
        Check(strText.find("Enabled=true") == std::string::npos && strText.find("SleepUntil=8") == std::string::npos &&
                  strText.find("BypassKey=Shift") == std::string::npos && strText.find("SleepUntil=20") != std::string::npos,
              "save: old values replaced in place, no duplicates");
        ::DeleteFileA(strPath);
    }

    std::printf("\n== %d checks, %d FAIL ==\n", g_iChecks, g_iFails);
    return g_iFails;
}
