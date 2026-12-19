// Offline unit test for CompanionGuardLogic.h (engine-free part of Script_CompanionGuard.dll).
// Exit code = number of failed checks. Run: ctest -C Release in mod\build.

#include "CompanionGuardLogic.h"

#include <cmath>
#include <cstdio>

using namespace companionguard;

static int g_iFails = 0, g_iChecks = 0;

static void Check(bool a_bOk, char const *a_strWhat)
{
    ++g_iChecks;
    if (!a_bOk)
        ++g_iFails;
    std::printf("[%s] %s\n", a_bOk ? "PASS" : "FAIL", a_strWhat);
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
