// Offline unit test of ResistanceHudLogic.h / ResistanceHudMenu.h (no game needed).
// Usage: ResistanceHUD_UnitTest.exe [TotalRebalance Script_NewBalance.dll] [Y_01 Script_NewBalance.dll]
//   With the path, also checks that the lookup signature occurs exactly once in that file.
#include "ResistanceHudLogic.h"
#include "ResistanceHudMenu.h"

#include <cstdio>
#include <vector>

static int g_iFails = 0;
static int g_iChecks = 0;

#define CHECK(cond)                                                                                                    \
    do                                                                                                                 \
    {                                                                                                                  \
        g_iChecks++;                                                                                                   \
        if (!(cond))                                                                                                   \
        {                                                                                                              \
            g_iFails++;                                                                                                \
            std::printf("FAIL line %d: %s\n", __LINE__, #cond);                                                        \
        }                                                                                                              \
    } while (0)

using namespace reshud;

static void TestLevels()
{
    CHECK(DescribeLevel(0).eKind == EKind_Immune && DescribeLevel(0).iPercent == 0);
    CHECK(DescribeLevel(1).eKind == EKind_Normal && DescribeLevel(1).iPercent == 100);
    CHECK(DescribeLevel(2).eKind == EKind_Weak && DescribeLevel(2).iPercent == 150);
    CHECK(DescribeLevel(3).eKind == EKind_Resist && DescribeLevel(3).iPercent == 50);
    CHECK(DescribeLevel(4).eKind == EKind_Weak && DescribeLevel(4).iPercent == 125);
    CHECK(DescribeLevel(5).eKind == EKind_Resist && DescribeLevel(5).iPercent == 75);
    CHECK(DescribeLevel(6).eKind == EKind_Normal);
    CHECK(DescribeLevel(-1).eKind == EKind_Normal);
    CHECK(DamageTypeOfColumn(EColumn_Impact) == 1 && DamageTypeOfColumn(EColumn_Lightning) == 6);
}

static void TestTexts()
{
    CHECK(MultiplierText(DescribeLevel(2), ELanguage_Russian) == L"\x00D7" L"1.5");
    CHECK(MultiplierText(DescribeLevel(4), ELanguage_English) == L"\x00D7" L"1.25");
    CHECK(MultiplierText(DescribeLevel(5), ELanguage_English) == L"\x00D7" L"0.75");
    CHECK(MultiplierText(DescribeLevel(3), ELanguage_English) == L"\x00D7" L"0.5");
    CHECK(MultiplierText(DescribeLevel(1), ELanguage_English) == L"\x00D7" L"1");
    CHECK(MultiplierText(DescribeLevel(0), ELanguage_English) == L"immune");
    CHECK(MultiplierText(DescribeLevel(0), ELanguage_Russian) == L"\x0438\x043C\x043C\x0443\x043D");

    // FireGolem as the lookup returns it (table row starts Bla 0, Imp 2 - the lookup swaps the first two columns):
    // Impact 2, Blade 0, Missile 0, Fire 0, Ice 2, Lightning 2
    int const arrGolem[EColumn_Count] = {2, 0, 0, 0, 2, 2};
    SSegment arrSeg[EColumn_Count];
    int iCount = BuildSegments(arrGolem, false, ELanguage_English, arrSeg);
    CHECK(iCount == 6);
    CHECK(arrSeg[0].strText == L"Blunt \x00D7" L"1.5" && arrSeg[0].eKind == EKind_Weak);
    CHECK(arrSeg[1].strText == L"Edge: immune" && arrSeg[1].eKind == EKind_Immune);
    CHECK(arrSeg[3].strText == L"Fire: immune");

    // SimpleWolf: 1 1 4 4 5 1 -> only the three non-x1 columns
    int const arrWolf[EColumn_Count] = {1, 1, 4, 4, 5, 1};
    iCount = BuildSegments(arrWolf, false, ELanguage_Russian, arrSeg);
    CHECK(iCount == 3);
    CHECK(arrSeg[0].strText == std::wstring(L"\x041F\x0440\x043E\x043D\x0438\x043A. \x00D7") + L"1.25");
    CHECK(arrSeg[2].eKind == EKind_Resist);
    CHECK(BuildSegments(arrWolf, true, ELanguage_Russian, arrSeg) == 6);

    int const arrPlain[EColumn_Count] = {1, 1, 1, 1, 1, 1};
    CHECK(BuildSegments(arrPlain, false, ELanguage_Russian, arrSeg) == 1);
    CHECK(arrSeg[0].strText == std::wstring(L"\x0421\x0442\x0430\x043D\x0434\x0430\x0440\x0442\x043D\x044B\x0435 "
                                            L"\x0441\x043E\x043F\x0440\x043E\x0442\x0438\x0432\x043B\x0435\x043D\x0438\x044F"));
    CHECK(arrSeg[0].eKind == EKind_Normal);
    CHECK(BuildSegments(arrPlain, false, ELanguage_English, arrSeg) == 1 && arrSeg[0].strText == L"Standard resistances");
    CHECK(BuildSegments(arrPlain, true, ELanguage_English, arrSeg) == 6); // ShowNormal: the six x1 columns instead
}

static void TestSettings()
{
    CHECK(ParseBool("true", false) && ParseBool("1", false) && !ParseBool("false", true) && ParseBool("", true));
    CHECK(!ParseBool("0", true) && !ParseBool("no", true) && !ParseBool("False", true) && !ParseBool("N", true) &&
          ParseBool(nullptr, true) && !ParseBool(nullptr, false));
    CHECK(ParseInt(nullptr, 7) == 7 && ParseInt("", 7) == 7);
    CHECK(std::string(LanguageName(ELanguage_English)) == "en" && std::string(LanguageName(ELanguage_Russian)) == "ru");
    CHECK(SSettings().bEnabled && !SSettings().bShowNormal && SSettings().bFontBold);
    CHECK(ParseInt("16", 0) == 16 && ParseInt("-4", 0) == -4 && ParseInt("x", 7) == 7 && ParseInt("12 ; c", 0) == 12);
    CHECK(ParseInt("12abc", 5) == 5);
    CHECK(ParseLanguage("en") == ELanguage_English && ParseLanguage("ru") == ELanguage_Russian &&
          ParseLanguage("") == ELanguage_Russian);
    CHECK(ClampFontSize(2) == 8 && ClampFontSize(99) == 48 && ClampFontSize(16) == 16);
    CHECK(ClampOffsetY(-500) == -100 && ClampOffsetY(500) == 200);

    SSettings s;
    SMenuValues v = MenuValuesFrom(s);
    v.iLanguage = 7;
    v.iFontSize = 100;
    v.bShowNormal = true;
    SyncMenu(v, s);
    CHECK(v.iLanguage == ELanguage_Russian && s.iLanguage == ELanguage_Russian);
    CHECK(v.iFontSize == 48 && s.iFontSize == 48);
    CHECK(s.bShowNormal);

    scriptsmenu::SScriptMenuVar arrVars[EMenuVarCount];
    FillMenuVars(v, arrVars);
    CHECK(arrVars[0].pValue == &v.bEnabled && arrVars[0].iType == scriptsmenu::EVarType_Bool);
    CHECK(arrVars[5].pValue == &v.iFontSize && arrVars[5].iType == scriptsmenu::EVarType_Int);
    CHECK(arrVars[1].pValue == &v.iShowMode && arrVars[2].pValue == &v.iShowKey);
    CHECK(arrVars[2].iType == scriptsmenu::EVarType_Key);
    for (auto const &Var : arrVars)
        for (char const *p = Var.pLabel; *p; p++)
            CHECK(static_cast<unsigned char>(*p) < 0x80); // ProggyClean: ASCII only
}

static void TestShowKey()
{
    CHECK(ParseShowMode("always") == EShowMode_Always && ParseShowMode("hold") == EShowMode_Hold &&
          ParseShowMode("Toggle") == EShowMode_Toggle && ParseShowMode("1") == EShowMode_Hold &&
          ParseShowMode("2") == EShowMode_Toggle && ParseShowMode("") == EShowMode_Always &&
          ParseShowMode("x") == EShowMode_Always && ParseShowMode(" hold") == EShowMode_Hold);
    CHECK(!std::strcmp(ShowModeName(EShowMode_Hold), "hold") && !std::strcmp(ShowModeName(7), "always"));

    char strKey[32];
    NormalizeKeyName("  left   alt ; comment", "TAB", strKey);
    CHECK(!std::strcmp(strKey, "LEFT ALT"));
    NormalizeKeyName("", "LEFT ALT", strKey);
    CHECK(!std::strcmp(strKey, "LEFT ALT"));
    NormalizeKeyName("f", "LEFT ALT", strKey);
    CHECK(!std::strcmp(strKey, "F"));

    SShowKeyState k;
    CHECK(k.Update(EShowMode_Always, false) && k.Update(EShowMode_Always, true));
    SShowKeyState h;
    CHECK(!h.Update(EShowMode_Hold, false) && h.Update(EShowMode_Hold, true) && h.Update(EShowMode_Hold, true) &&
          !h.Update(EShowMode_Hold, false));
    SShowKeyState t;
    CHECK(!t.Update(EShowMode_Toggle, false)); // starts off
    CHECK(t.Update(EShowMode_Toggle, true));   // press -> on
    CHECK(t.Update(EShowMode_Toggle, true));   // still held: stays on, no flip per frame
    CHECK(t.Update(EShowMode_Toggle, false));  // released: stays on
    CHECK(!t.Update(EShowMode_Toggle, true));  // press again -> off
    CHECK(!t.Update(EShowMode_Toggle, false));
    SShowKeyState t2;
    t2.Update(EShowMode_Hold, true);            // key held while still in hold mode...
    CHECK(!t2.Update(EShowMode_Toggle, true));  // ...switching to toggle does not count as a press

    SSettings s;
    s.iShowKeyCode = 56;
    SMenuValues v = MenuValuesFrom(s);
    CHECK(v.iShowKey == 56 && v.iShowMode == EShowMode_Always);
    v.iShowMode = 5;
    v.iShowKey = 0; // capture cancelled
    SyncMenu(v, s);
    CHECK(s.iShowMode == EShowMode_Always && v.iShowMode == EShowMode_Always && s.iShowKeyCode == 56);
    v.iShowMode = EShowMode_Toggle;
    v.iShowKey = 15;
    SyncMenu(v, s);
    CHECK(s.iShowMode == EShowMode_Toggle && s.iShowKeyCode == 15);
}

// "New Balance and Combat" (Y_01): classes decoded from Script_NewBalance.dll+0x1AE40.
static SY01Victim V(int a_iSpecies, int a_iClass = 0, bool a_bIce = false, bool a_bStone = false, bool a_bFrozen = false)
{
    SY01Victim v;
    v.iSpecies = a_iSpecies;
    v.iClass = a_iClass;
    v.bNameIce = a_bIce;
    v.bNameStone = a_bStone;
    v.bFrozen = a_bFrozen;
    return v;
}

static void TestY01()
{
    // physical: Impact(1) Blade(2) Missile(3)
    CHECK(Y01Level(V(ESpecies_Skeleton), 1) == 2 && Y01Level(V(ESpecies_Golem), 1) == 2);
    CHECK(Y01Level(V(0), 1) == 1 && Y01Level(V(ESpecies_Zombie), 1) == 1 && Y01Level(V(ESpecies_IceGolem), 1) == 1);
    CHECK(Y01Level(V(ESpecies_Skeleton), 2) == 5 && Y01Level(V(ESpecies_Golem), 2) == 3 && Y01Level(V(0), 2) == 1);
    CHECK(Y01Level(V(ESpecies_Troll), 3) == 3 && Y01Level(V(ESpecies_Skeleton), 3) == 1 && Y01Level(V(0), 3) == 1);
    // Fire(4)
    CHECK(Y01Level(V(ESpecies_Zombie), 4) == 2 && Y01Level(V(ESpecies_IceGolem), 4) == 2);
    CHECK(Y01Level(V(ESpecies_Demon), 4) == 3);
    CHECK(Y01Level(V(ESpecies_FireVaran), 4) == 3 && Y01Level(V(ESpecies_FireGolem), 4) == 3 &&
          Y01Level(V(ESpecies_Dragon), 4) == 3);
    CHECK(Y01Level(V(ESpecies_Dragon, 0, true), 4) == 2); // an "Ice..." dragon burns
    CHECK(Y01Level(V(0, EClass_Mage), 4) == 5 && Y01Level(V(0, 3), 4) == 1 && Y01Level(V(ESpecies_Skeleton), 4) == 1);
    // Ice(5)
    CHECK(Y01Level(V(ESpecies_Skeleton), 5) == 3 && Y01Level(V(ESpecies_Zombie), 5) == 3);
    CHECK(Y01Level(V(ESpecies_IceGolem), 5) == 3);
    CHECK(Y01Level(V(ESpecies_FireGolem), 5) == 2 && Y01Level(V(ESpecies_FireGolem, 0, false, false, true), 5) == 3);
    CHECK(Y01Level(V(0), 5) == 1 && Y01Level(V(0, EClass_Mage), 5) == 5);
    CHECK(Y01Level(V(0, 0, false, false, true), 5) == 3); // a frozen victim
    CHECK(Y01Level(V(ESpecies_Dragon), 5) == 1);
    // Lightning(6)
    CHECK(Y01Level(V(ESpecies_Golem), 6) == 2 && Y01Level(V(0), 6) == 1 && Y01Level(V(0, EClass_Mage), 6) == 5);
    CHECK(Y01Level(V(ESpecies_Dragon, 0, false, true), 6) == 2 && Y01Level(V(ESpecies_Dragon), 6) == 1);
    // out of range types
    CHECK(Y01Level(V(ESpecies_Golem), 0) == 1 && Y01Level(V(ESpecies_Golem), 7) == 1 && Y01Level(V(ESpecies_Golem), -1) == 1);
    // display codes and numbers (ini of the build: Weak 1.6, Strong 0.5, SlightlyWeak 1.2, SlightlyStrong 0.8)
    CHECK(Y01DisplayCode(1) == 1 && Y01DisplayCode(0) == 1 && Y01DisplayCode(6) == 1);
    CHECK(DescribeLevel(Y01DisplayCode(2)).iPercent == 160 && DescribeLevel(Y01DisplayCode(2)).eKind == EKind_Weak);
    CHECK(DescribeLevel(Y01DisplayCode(3)).iPercent == 50 && DescribeLevel(Y01DisplayCode(3)).eKind == EKind_Resist);
    CHECK(DescribeLevel(Y01DisplayCode(4)).iPercent == 120 && DescribeLevel(Y01DisplayCode(4)).eKind == EKind_Weak);
    CHECK(DescribeLevel(Y01DisplayCode(5)).iPercent == 80 && DescribeLevel(Y01DisplayCode(5)).eKind == EKind_Resist);
    CHECK(MultiplierText(DescribeLevel(12), ELanguage_English) == L"\x00D7" L"1.6");
    CHECK(MultiplierText(DescribeLevel(15), ELanguage_English) == L"\x00D7" L"0.8");
    // a golem line: Impact x1.6, Blade x0.5, Lightning x1.6
    int arrLv[EColumn_Count];
    for (int c = 0; c < EColumn_Count; c++)
        arrLv[c] = Y01DisplayCode(Y01Level(V(ESpecies_Golem), DamageTypeOfColumn(c)));
    SSegment arrSeg[EColumn_Count];
    CHECK(BuildSegments(arrLv, false, ELanguage_English, arrSeg) == 3);
    CHECK(arrSeg[0].strText == L"Blunt \x00D7" L"1.6" && arrSeg[1].strText == L"Edge \x00D7" L"0.5" &&
          arrSeg[2].strText == L"Lightning \x00D7" L"1.6");
}

static void TestY01Signature(char const *a_strDll)
{
    std::vector<unsigned char> arrData(300, 0xCC);
    for (size_t i = 0; i < g_uY01SignatureSize; i++)
        arrData[40 + i] = g_arrY01Signature[i] >= 0 ? static_cast<unsigned char>(g_arrY01Signature[i]) : 0x42;
    size_t arrHits[4];
    CHECK(FindY01Signature(arrData.data(), arrData.size(), arrHits, 4) == 1 && arrHits[0] == 40);
    arrData[40 + 80] ^= 0xFF; // the "cmp eax,6" part
    CHECK(FindY01Signature(arrData.data(), arrData.size(), arrHits, 4) == 0);
    // the two signatures never match each other's build
    std::vector<unsigned char> arrTr(300, 0xCC);
    for (size_t i = 0; i < g_uLookupSignatureSize; i++)
        arrTr[10 + i] = g_arrLookupSignature[i] >= 0 ? static_cast<unsigned char>(g_arrLookupSignature[i]) : 0x42;
    CHECK(FindY01Signature(arrTr.data(), arrTr.size(), arrHits, 4) == 0);

    if (!a_strDll)
        return;
    FILE *f = std::fopen(a_strDll, "rb");
    CHECK(f != nullptr);
    if (!f)
        return;
    std::vector<unsigned char> arrFile;
    unsigned char buf[65536];
    size_t n;
    while ((n = std::fread(buf, 1, sizeof(buf), f)) > 0)
        arrFile.insert(arrFile.end(), buf, buf + n);
    std::fclose(f);
    size_t uFound = FindY01Signature(arrFile.data(), arrFile.size(), arrHits, 4);
    std::printf("Y01 signature in %s: %u hit(s) at file offset 0x%X%s\n", a_strDll, static_cast<unsigned>(uFound),
                static_cast<unsigned>(uFound ? arrHits[0] : 0), uFound == 1 ? "" : "  <-- expected 1");
    CHECK(uFound == 1);
    CHECK(FindSignature(arrFile.data(), arrFile.size(), arrHits, 4) == 0); // not the TotalRebalance build
}

static void TestSignature(char const *a_strDll)
{
    // synthetic: exact copy found once, a changed fixed byte not found
    std::vector<unsigned char> arrData(300, 0xCC);
    for (size_t i = 0; i < g_uLookupSignatureSize; i++)
        arrData[50 + i] = g_arrLookupSignature[i] >= 0 ? static_cast<unsigned char>(g_arrLookupSignature[i]) : 0x42;
    size_t arrHits[4];
    CHECK(FindSignature(arrData.data(), arrData.size(), arrHits, 4) == 1 && arrHits[0] == 50);
    arrData[50 + 40] ^= 0xFF; // inside "8B 46 34 8B 40 1C"
    CHECK(FindSignature(arrData.data(), arrData.size(), arrHits, 4) == 0);

    if (!a_strDll)
        return;
    FILE *f = std::fopen(a_strDll, "rb");
    CHECK(f != nullptr);
    if (!f)
        return;
    std::vector<unsigned char> arrFile;
    unsigned char buf[65536];
    size_t n;
    while ((n = std::fread(buf, 1, sizeof(buf), f)) > 0)
        arrFile.insert(arrFile.end(), buf, buf + n);
    std::fclose(f);
    size_t uFound = FindSignature(arrFile.data(), arrFile.size(), arrHits, 4);
    std::printf("signature in %s: %u hit(s)%s\n", a_strDll, static_cast<unsigned>(uFound),
                uFound == 1 ? "" : "  <-- expected 1");
    CHECK(uFound == 1);
}

int main(int argc, char **argv)
{
    TestLevels();
    TestTexts();
    TestSettings();
    TestShowKey();
    TestSignature(argc > 1 && argv[1][0] ? argv[1] : nullptr);
    TestY01();
    TestY01Signature(argc > 2 && argv[2][0] ? argv[2] : nullptr);
    std::printf("%d checks, %d failed\n", g_iChecks, g_iFails);
    return g_iFails;
}
