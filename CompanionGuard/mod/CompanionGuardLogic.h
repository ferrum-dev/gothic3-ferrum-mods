// Engine-free logic of Script_CompanionGuard.dll (standard C++ only). Tested by tests\CompanionGuardLogicTest.cpp.
#pragma once

#include <cstdlib>
#include <cstring>

namespace companionguard
{

// gEPartyMemberType (gCParty_PS.PartyMemberType)
enum EPartyType
{
    EPartyType_None = 0,
    EPartyType_Party = 1,
    EPartyType_Mob = 2,
    EPartyType_Slave = 3,
    EPartyType_Controlled = 4,
    EPartyType_Summoned = 5
};

inline char const *PartyTypeName(int a_iType)
{
    switch (a_iType)
    {
    case EPartyType_None: return "None";
    case EPartyType_Party: return "Party";
    case EPartyType_Mob: return "Mob";
    case EPartyType_Slave: return "Slave";
    case EPartyType_Controlled: return "Controlled";
    case EPartyType_Summoned: return "Summoned";
    default: return "?";
    }
}

// Who gets the bonuses when the player leads the party: companions (Party), hired fighters / quest followers (Mob)
// and following slaves (Slave). Summons and mind-controlled NPCs are not companions (user decision 2026-12-10).
inline bool IsProtectedPartyType(int a_iType)
{
    return a_iType == EPartyType_Party || a_iType == EPartyType_Mob || a_iType == EPartyType_Slave;
}

inline bool EqualsNoCase(char const *a, char const *b)
{
    if (!a || !b)
        return false;
    for (; *a && *b; ++a, ++b)
    {
        char ca = (*a >= 'A' && *a <= 'Z') ? static_cast<char>(*a - 'A' + 'a') : *a;
        char cb = (*b >= 'A' && *b <= 'Z') ? static_cast<char>(*b - 'A' + 'a') : *b;
        if (ca != cb)
            return false;
    }
    return *a == *b;
}

// Routine tasks that mean "dead" (Script_Game, NewBalance, Statuses, Chszonszcze). ZS_Deadlock is not death.
inline bool IsDeathTask(char const *a_strTask)
{
    return EqualsNoCase(a_strTask, "ZS_Dead") || EqualsNoCase(a_strTask, "ZS_RagDollDead") ||
           EqualsNoCase(a_strTask, "ZS_PiercedDead");
}

// Current routine state of an NPC that follows the player (ZS_FollowPlayer, ZS_FollowPlayer_Loop, ...).
inline bool IsFollowState(char const *a_strState)
{
    return a_strState && std::strstr(a_strState, "Follow") != nullptr;
}

inline bool ParseBool(char const *a_strValue, bool a_bDefault)
{
    if (EqualsNoCase(a_strValue, "true") || EqualsNoCase(a_strValue, "1") || EqualsNoCase(a_strValue, "yes"))
        return true;
    if (EqualsNoCase(a_strValue, "false") || EqualsNoCase(a_strValue, "0") || EqualsNoCase(a_strValue, "no"))
        return false;
    return a_bDefault;
}

inline float ParseFloat(char const *a_strValue, float a_fDefault)
{
    if (!a_strValue)
        return a_fDefault;
    char *pEnd = nullptr;
    double d = std::strtod(a_strValue, &pEnd);
    return (pEnd && pEnd != a_strValue) ? static_cast<float>(d) : a_fDefault;
}

inline float ClampFactor(float a_fValue, float a_fMax)
{
    if (!(a_fValue >= 0.0f)) // also NaN
        return 0.0f;
    return a_fValue > a_fMax ? a_fMax : a_fValue;
}

enum EScaled
{
    EScaled_None = 0,
    EScaled_Dealt = 1,
    EScaled_Taken = 2
};

// NPC-vs-NPC damage at NewBalance's multiply spot: NewBalance's own factor first, then the companion factor.
// Companion vs companion and stranger vs stranger stay as NewBalance computes them. Truncates like cvttss2si.
inline int ScaleNpcDamage(int a_iDamage, float a_fNpcFactor, bool a_bVictimCompanion, bool a_bAttackerCompanion,
                          bool a_bEnabled, float a_fTaken, float a_fDealt, int *a_pScaled = nullptr)
{
    float f = static_cast<float>(a_iDamage) * a_fNpcFactor;
    int iScaled = EScaled_None;
    if (a_bEnabled)
    {
        if (a_bAttackerCompanion && !a_bVictimCompanion)
        {
            f *= a_fDealt;
            iScaled = EScaled_Dealt;
        }
        else if (a_bVictimCompanion && !a_bAttackerCompanion)
        {
            f *= a_fTaken;
            iScaled = EScaled_Taken;
        }
    }
    if (a_pScaled)
        *a_pScaled = iScaled;
    if (!(f > -1.0e9f && f < 1.0e9f))
        return 0;
    return static_cast<int>(f);
}

// Names of party members already written to the log ("party: member X"), so each one is logged once.
// 1.2.1: when the table is full, one line says so and later new names are not logged (1.2.0 logged every new name
// once a second after 32 names).
struct SSeenNames
{
    static int const MAX = 32;
    static int const NAME_LEN = 64;
    char arrNames[MAX][NAME_LEN];
    int iCount;
    bool bFullReported;
};

enum ESeen
{
    ESeen_Known = 0,    // logged before: nothing to write
    ESeen_New = 1,      // first time: write the member line
    ESeen_FullFirst = 2, // table full, first unknown name: write "no longer logged" once
    ESeen_Full = 3      // table full, later unknown names: nothing to write
};

inline ESeen NoteSeen(SSeenNames &a_Seen, char const *a_strName)
{
    char const *strName = a_strName ? a_strName : "?";
    for (int k = 0; k < a_Seen.iCount; k++)
        if (std::strncmp(a_Seen.arrNames[k], strName, SSeenNames::NAME_LEN - 1) == 0)
            return ESeen_Known;
    if (a_Seen.iCount < SSeenNames::MAX)
    {
        char *pDst = a_Seen.arrNames[a_Seen.iCount++];
        int i = 0;
        for (; i < SSeenNames::NAME_LEN - 1 && strName[i]; i++)
            pDst[i] = strName[i];
        pDst[i] = 0;
        return ESeen_New;
    }
    if (a_Seen.bFullReported)
        return ESeen_Full;
    a_Seen.bFullReported = true;
    return ESeen_FullFirst;
}

} // namespace companionguard
