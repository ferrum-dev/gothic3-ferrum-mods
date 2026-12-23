// Offline unit test for CompanionGuardLogic.h (engine-free part of Script_CompanionGuard.dll).
// Exit code = number of failed checks. Run: ctest -C Release in mod\build.

#include "CompanionGuardLogic.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

using namespace companionguard;

static int g_iFails = 0, g_iChecks = 0;

static void Check(bool a_bOk, char const *a_strWhat)
{
    ++g_iChecks;
    if (!a_bOk)
        ++g_iFails;
    std::printf("[%s] %s\n", a_bOk ? "PASS" : "FAIL", a_strWhat);
}


static bool ReadFile(std::string const &a_strPath, std::vector<unsigned char> &a_Out)
{
    FILE *f = std::fopen(a_strPath.c_str(), "rb");
    if (!f)
        return false;
    unsigned char buf[65536];
    size_t n;
    a_Out.clear();
    while ((n = std::fread(buf, 1, sizeof(buf), f)) > 0)
        a_Out.insert(a_Out.end(), buf, buf + n);
    std::fclose(f);
    return true;
}

// Real Script_NewBalance.dll builds (Union+ launcher folders under G3_GAME_DIR); a missing file is a SKIP, not a pass
static void CheckRealBuild(char const *a_strMod, char const *a_strName, size_t a_uExpectedSite, unsigned a_uAttacker,
                           unsigned a_uVictim, bool a_bFileOffsetIsRva)
{
    char const *strGame = std::getenv("G3_GAME_DIR");
    std::vector<unsigned char> Data;
    std::string strPath = std::string(strGame ? strGame : "") + "\\Union+ v1.8.2\\Mods\\" + a_strMod +
                          "\\ScriptFiles\\scripts\\Script_NewBalance.dll";
    if (!strGame || !ReadFile(strPath, Data))
    {
        std::printf("[SKIP] %s: file not found (%s)\n", a_strName, strPath.c_str());
        return;
    }
    SDamageMatch M;
    FindDamageSite(Data.data(), Data.size(), &M);
    char strWhat[200];
    std::snprintf(strWhat, sizeof(strWhat), "real %s: pattern found exactly once", a_strName);
    Check(M.iCount == 1, strWhat);
    if (M.iCount != 1)
        return;
    std::snprintf(strWhat, sizeof(strWhat), "real %s: variant, site file offset 0x%zX, esp offsets 0x%X/0x%X", a_strName,
                  a_uExpectedSite, a_uAttacker, a_uVictim);
    Check(M.pVariant && M.uMatchOffset + M.pVariant->uSiteOffset == a_uExpectedSite &&
              M.pVariant->uAttackerDisp == a_uAttacker && M.pVariant->uVictimDisp == a_uVictim,
          strWhat);
    (void)a_bFileOffsetIsRva;
}

int main()
{
    // who is protected
    Check(IsProtectedPartyType(EPartyType_Party), "Party (Gorn, Georg) protected");
    Check(IsProtectedPartyType(EPartyType_Mob), "Mob (hired fighter / quest follower) protected");
    Check(IsProtectedPartyType(EPartyType_Slave), "Slave following the player protected");
    Check(!IsProtectedPartyType(EPartyType_Summoned), "Summoned not protected (user decision)");
    Check(!IsProtectedPartyType(EPartyType_Controlled), "Controlled (control spell) not protected");
    Check(!IsProtectedPartyType(EPartyType_None), "None not protected");
    Check(!IsProtectedPartyType(-1) && !IsProtectedPartyType(99), "invalid types not protected");
    Check(!std::strcmp(PartyTypeName(2), "Mob") && !std::strcmp(PartyTypeName(42), "?"), "PartyTypeName");

    // death states
    Check(IsDeathTask("ZS_RagDollDead"), "ZS_RagDollDead is death");
    Check(IsDeathTask("ZS_Dead") && IsDeathTask("zs_dead"), "ZS_Dead is death, any case");
    Check(IsDeathTask("ZS_PiercedDead"), "ZS_PiercedDead is death");
    Check(!IsDeathTask("ZS_Deadlock"), "ZS_Deadlock is not death");
    Check(!IsDeathTask("ZS_Unconscious") && !IsDeathTask("ZS_PiercedKO"), "knock-out states are not death");
    Check(!IsDeathTask("") && !IsDeathTask(nullptr), "empty / null is not death");
    Check(IsFollowState("ZS_FollowPlayer_Loop") && !IsFollowState("ZS_Attack") && !IsFollowState(nullptr),
          "follow state detection");

    // ini parsing
    Check(ParseBool("TRUE", false) && !ParseBool("no", true) && ParseBool("garbage", true) &&
              !ParseBool(nullptr, false),
          "ParseBool");
    Check(!ParseBool("false", true) && !ParseBool("0", true) && ParseBool("1", false) && ParseBool("yes", false),
          "ParseBool: every way to write on and off");
    Check(!EqualsNoCase("no", "not") && !EqualsNoCase("not", "no"), "EqualsNoCase: a prefix is not equal");
    Check(ParseFloat("0.75", 1.0f) == 0.75f && ParseFloat("x", 2.0f) == 2.0f && ParseFloat(nullptr, 3.0f) == 3.0f,
          "ParseFloat");
    Check(ClampFactor(-1.0f, 2.0f) == 0.0f && ClampFactor(5.0f, 2.0f) == 2.0f && ClampFactor(NAN, 2.0f) == 0.0f &&
              ClampFactor(0.5f, 2.0f) == 0.5f,
          "ClampFactor");

    // damage scaling (NewBalance factor 0.5, taken 0.5, dealt 2)
    int iScaled = -1;
    Check(ScaleNpcDamage(100, 0.5f, false, false, true, 0.5f, 2.0f, &iScaled) == 50 && iScaled == EScaled_None,
          "stranger vs stranger: only NewBalance x0.5");
    Check(ScaleNpcDamage(100, 0.5f, false, true, true, 0.5f, 2.0f, &iScaled) == 100 && iScaled == EScaled_Dealt,
          "companion hits monster: x0.5 x2 = 100");
    Check(ScaleNpcDamage(100, 0.5f, true, false, true, 0.5f, 2.0f, &iScaled) == 25 && iScaled == EScaled_Taken,
          "monster hits companion: x0.5 x0.5 = 25");
    Check(ScaleNpcDamage(100, 0.5f, true, true, true, 0.5f, 2.0f, &iScaled) == 50 && iScaled == EScaled_None,
          "companion vs companion unchanged");
    Check(ScaleNpcDamage(100, 0.5f, true, false, false, 0.5f, 2.0f, &iScaled) == 50 && iScaled == EScaled_None,
          "Enabled=false: unchanged");
    Check(ScaleNpcDamage(33, 0.5f, false, false, true, 1.0f, 1.0f) == 16, "truncates like cvttss2si (16.5 -> 16)");
    Check(ScaleNpcDamage(2000000000, 1.0f, false, true, true, 1.0f, 10.0f) == 0, "overflow -> 0");


    // finding the multiply spot in NewBalance builds (synthetic buffers)
    {
        std::vector<unsigned char> Buf(300, 0x90);
        SDamageMatch M;
        FindDamageSite(Buf.data(), Buf.size(), &M);
        Check(M.iCount == 0 && !M.pVariant, "no pattern in an empty buffer: 0 hits");
        for (size_t v = 0; v < g_uDamageVariants; v++)
        {
            SDamageVariant const &Var = g_arrDamageVariants[v];
            std::vector<unsigned char> B(500, 0x90);
            for (size_t k = 0; k < Var.uSize; k++)
                B[100 + k] = Var.pPattern[k] == 0x100 ? 0xAB : static_cast<unsigned char>(Var.pPattern[k]);
            FindDamageSite(B.data(), B.size(), &M);
            Check(M.iCount == 1 && M.pVariant == &Var && M.uMatchOffset == 100, "synthetic copy of a variant: found once");
            Check(Var.uSiteOffset + DAMAGE_SITE_SIZE == Var.uSize, "site + 19 bytes ends at the pattern end");
            Check(Var.pPattern[Var.uSiteOffset] == 0x66 && Var.pPattern[Var.uSiteOffset + DAMAGE_FLOAT_OPERAND - 1] == 0x05 &&
                      Var.pPattern[Var.uSiteOffset + DAMAGE_FLOAT_OPERAND] == 0x100,
                  "site starts at movd and the float operand follows mulss 05");
            for (size_t k = 0; k < Var.uSize; k++)
                B[300 + k] = B[100 + k];
            FindDamageSite(B.data(), B.size(), &M);
            Check(M.iCount == 2, "the pattern twice: 2 hits (the mod refuses to patch)");
        }
    }
    CheckRealBuild("Y_05_TotalRebalance", "Total Rebalance 2026-09-23", 0x201B5, 0x128, 0x80, false);
    CheckRealBuild("Y_01_NewBalance", "New Balance and Combat 2026-03-21", 0x14568, 0x1B0, 0x48, false);

    // party log: each name once; a full table is reported once, then silence (1.2.0 logged every second)
    static SSeenNames s_Seen = {};
    Check(NoteSeen(s_Seen, "Gorn") == ESeen_New && NoteSeen(s_Seen, "Gorn") == ESeen_Known, "name logged once");
    Check(NoteSeen(s_Seen, "gorn") == ESeen_New, "names compare case-sensitively, as the engine names");
    Check(NoteSeen(s_Seen, nullptr) == ESeen_New && NoteSeen(s_Seen, "?") == ESeen_Known, "no name -> \"?\"");
    char strLong[100];
    for (int i = 0; i < 99; i++)
        strLong[i] = 'a' + i % 26;
    strLong[99] = 0;
    Check(NoteSeen(s_Seen, strLong) == ESeen_New && NoteSeen(s_Seen, strLong) == ESeen_Known,
          "a name longer than the slot is still known the next time");
    char strName[16];
    int iNew = 0;
    for (int i = s_Seen.iCount; i < SSeenNames::MAX; i++)
    {
        std::snprintf(strName, sizeof(strName), "Npc%d", i);
        iNew += NoteSeen(s_Seen, strName) == ESeen_New ? 1 : 0;
    }
    Check(s_Seen.iCount == SSeenNames::MAX && iNew == SSeenNames::MAX - 4, "table fills up to MAX names");
    Check(NoteSeen(s_Seen, "Npc31") == ESeen_Known, "a stored name stays known when the table is full");
    Check(NoteSeen(s_Seen, "Diego") == ESeen_FullFirst, "first name past MAX: one 'no longer logged' line");
    Check(NoteSeen(s_Seen, "Diego") == ESeen_Full && NoteSeen(s_Seen, "Milten") == ESeen_Full,
          "later names past MAX: nothing (no line every second)");

    std::printf("%d checks, %d FAIL\n", g_iChecks, g_iFails);
    return g_iFails;
}
