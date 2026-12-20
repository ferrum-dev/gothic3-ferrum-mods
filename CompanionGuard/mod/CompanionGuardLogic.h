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

// --- finding NewBalance's NPC-vs-NPC multiply spot ----------------------------------------------------------------
// The spot is "if neither side is the player: damage = (int)(damage * NPCDamageReductionMultiplicator)". Builds of
// Script_NewBalance.dll lay out the stack differently, so there is one byte pattern per known build. 0x100 = any byte
// (absolute addresses: imports and the float). The offsets of the attacker and victim entities from esp at the spot
// come from the same build (they are the operands of the two "lea ecx,[esp+N]" before the IsPlayer calls).
struct SDamageVariant
{
    char const *strName;
    unsigned short const *pPattern;
    size_t uSize;
    size_t uSiteOffset;      // movd xmm0,ebx: the first instruction that is replaced
    unsigned uAttackerDisp;  // [esp+N] = attacker Entity at the spot
    unsigned uVictimDisp;    // [esp+N] = victim Entity at the spot
};

// Total Rebalance build of 23.09.2026 (Script_NewBalance +0x20D93)
static unsigned short const g_arrPatternTotalRebalance[] = {
    0x8D, 0x8C, 0x24, 0x28, 0x01, 0x00, 0x00, 0xFF, 0x15, 0x100, 0x100, 0x100, 0x100, 0x84, 0xC0, 0x75, 0x24, 0x8D,
    0x8C, 0x24, 0x80, 0x00, 0x00, 0x00, 0xFF, 0x15, 0x100, 0x100, 0x100, 0x100, 0x84, 0xC0, 0x75, 0x13, 0x66, 0x0F,
    0x6E, 0xC3, 0x0F, 0x5B, 0xC0, 0xF3, 0x0F, 0x59, 0x05, 0x100, 0x100, 0x100, 0x100, 0xF3, 0x0F, 0x2C, 0xD8};

// New Balance and Combat build of 21.03.2026 (628224 bytes, file offset 0x14549; victim uses a short displacement)
static unsigned short const g_arrPatternNewBalance[] = {
    0x8D, 0x8C, 0x24, 0xB0, 0x01, 0x00, 0x00, 0xFF, 0x15, 0x100, 0x100, 0x100, 0x100, 0x84, 0xC0, 0x75, 0x21,
    0x8D, 0x4C, 0x24, 0x48, 0xFF, 0x15, 0x100, 0x100, 0x100, 0x100, 0x84, 0xC0, 0x75, 0x13, 0x66, 0x0F, 0x6E,
    0xC3, 0x0F, 0x5B, 0xC0, 0xF3, 0x0F, 0x59, 0x05, 0x100, 0x100, 0x100, 0x100, 0xF3, 0x0F, 0x2C, 0xD8};

static SDamageVariant const g_arrDamageVariants[] = {
    {"Total Rebalance 2026-09-23", g_arrPatternTotalRebalance,
     sizeof(g_arrPatternTotalRebalance) / sizeof(g_arrPatternTotalRebalance[0]), 0x22, 0x128, 0x80},
    {"New Balance and Combat 2026-03-21", g_arrPatternNewBalance,
     sizeof(g_arrPatternNewBalance) / sizeof(g_arrPatternNewBalance[0]), 0x1F, 0x1B0, 0x48}};
static size_t const g_uDamageVariants = sizeof(g_arrDamageVariants) / sizeof(g_arrDamageVariants[0]);

// the replaced block: movd / cvtdq2ps / mulss [factor] / cvttss2si = 4 + 3 + 8 + 4 bytes in both builds
static size_t const DAMAGE_SITE_SIZE = 19;
static size_t const DAMAGE_FLOAT_OPERAND = 11; // offset of the float address from the site start

struct SDamageMatch
{
    int iCount;                  // matches over all variants (a single one is required)
    SDamageVariant const *pVariant;
    size_t uMatchOffset;         // where the pattern starts
};

// Searches a_pData[0, a_uSize) for every variant; remembers the first hit, counts all of them.
inline void FindDamageSite(unsigned char const *a_pData, size_t a_uSize, SDamageMatch *a_pOut)
{
    a_pOut->iCount = 0;
    a_pOut->pVariant = nullptr;
    a_pOut->uMatchOffset = 0;
    for (size_t v = 0; v < g_uDamageVariants; v++)
    {
        SDamageVariant const &Var = g_arrDamageVariants[v];
        for (size_t i = 0; i + Var.uSize <= a_uSize; i++)
        {
            size_t k = 0;
            while (k < Var.uSize && (Var.pPattern[k] == 0x100 || a_pData[i + k] == Var.pPattern[k]))
                k++;
            if (k == Var.uSize)
            {
                if (a_pOut->iCount == 0)
                {
                    a_pOut->pVariant = &Var;
                    a_pOut->uMatchOffset = i;
                }
                a_pOut->iCount++;
            }
        }
    }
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
