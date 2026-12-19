// Script_CompanionGuard.dll - companions (Gorn, Diego, Milten, Lester, ...) take less damage, deal more damage and
// cannot be killed.
//
// Why: Script_NewBalance.dll (Union+ TotalRebalance) multiplies every NPC-vs-NPC hit by NPCDamageReductionMultiplicator
// (0.5) in both directions and ignores NPC armor, so companions die fast against strong monsters and barely hurt them.
//
// What this mod does (only for members of the player's party with PartyMemberType Party, Mob or Slave - companions,
// hired fighters, quest followers; summons and mind-controlled NPCs are not touched):
//  1. NPC-vs-NPC damage. NewBalance's AssessHit replacement multiplies the damage by its NPC-vs-NPC factor when neither
//     side is the player. That spot (found by a byte pattern, not by a fixed address) is redirected to this mod:
//     the original factor is still applied, then DamageDealt (attacker is a companion, victim is not) or
//     DamageTaken (victim is a companion, attacker is not). Companion vs companion stays unchanged.
//     Because this happens in the middle of AssessHit, everything after it (the "can be killed" cap, death and
//     knock-out decisions) already sees the changed number.
//  2. Immortal. The script function CanBeKilled (Script_Game.dll) returns 0 for companions. AssessHit then treats
//     them like the game's own unkillable NPCs: one hit takes at most 30 HP and never the last hit points.
//  3. Knock-out instead of death (1.1.0). Some damage still kills after that cap (NewBalance multiplies arrow hits by
//     1.2 on Hard with alternative balancing after the cap; other mods kill directly). So, for companions:
//     - script function IsDeadlyDamage returns 0: AssessHit then knocks them out (ZS_Unconscious / ZS_PiercedKO);
//     - PSRoutine::SetTask with a death state (ZS_Dead, ZS_RagDollDead, ZS_PiercedDead) becomes ZS_Unconscious;
//     - Entity::Kill does nothing but knock them out.
//     Every such case is written to the log with the state name.
//
// If the pattern in NewBalance is not found (other NewBalance version) part 1 is off and the log says so; part 2
// works without NewBalance. Settings: Ini\CompanionGuard.ini and page "CompanionGuard" in the F10 menu.
// Log: CompanionGuard.log in the game folder.

#include <g3sdk/Game.h>
#include <g3sdk/Script.h>
#include <g3sdk/util/Hook.h>
#include <g3sdk/util/Memory.h>
#include <g3sdk/util/Util.h>

#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "ScriptsMenuApi.h"
#include "CompanionGuardLogic.h"
#include "Version.h"

namespace
{

// --- log ---------------------------------------------------------------------------------------------------------

FILE *g_pLog = nullptr;

void Log(char const *a_strFormat, ...)
{
    if (!g_pLog)
        return;
    SYSTEMTIME t;
    ::GetLocalTime(&t);
    std::fprintf(g_pLog, "%02d:%02d:%02d  ", t.wHour, t.wMinute, t.wSecond);
    va_list args;
    va_start(args, a_strFormat);
    std::vfprintf(g_pLog, a_strFormat, args);
    va_end(args);
    std::fputc('\n', g_pLog);
    std::fflush(g_pLog);
}

// --- settings ----------------------------------------------------------------------------------------------------

struct SSettings
{
    bool bEnabled = true;
    bool bImmortal = true;
    float fDamageTaken = 0.5f; // factor on damage companions receive from NPCs/monsters
    float fDamageDealt = 2.0f; // factor on damage companions deal to NPCs/monsters
};

SSettings g_Settings;

using companionguard::ClampFactor;
using companionguard::ParseBool;
using companionguard::ParseFloat;

void GetIniPath(char (&a_strPath)[MAX_PATH])
{
    if (!::GetFullPathNameA("Ini\\CompanionGuard.ini", MAX_PATH, a_strPath, nullptr))
        a_strPath[0] = 0;
}

void ReadSettings()
{
    char strPath[MAX_PATH];
    GetIniPath(strPath);
    if (!strPath[0])
        return;
    if (::GetFileAttributesA(strPath) == INVALID_FILE_ATTRIBUTES)
        Log("settings: %s not found, using defaults", strPath);
    char strValue[64];
    SSettings &s = g_Settings;
    ::GetPrivateProfileStringA("Main", "Enabled", "true", strValue, sizeof(strValue), strPath);
    s.bEnabled = ParseBool(strValue, true);
    ::GetPrivateProfileStringA("Main", "Immortal", "true", strValue, sizeof(strValue), strPath);
    s.bImmortal = ParseBool(strValue, true);
    ::GetPrivateProfileStringA("Main", "DamageTaken", "0.5", strValue, sizeof(strValue), strPath);
    s.fDamageTaken = ClampFactor(ParseFloat(strValue, 0.5f), 2.0f);
    ::GetPrivateProfileStringA("Main", "DamageDealt", "2.0", strValue, sizeof(strValue), strPath);
    s.fDamageDealt = ClampFactor(ParseFloat(strValue, 2.0f), 10.0f);
    Log("settings: Enabled=%d Immortal=%d DamageTaken=%.2f DamageDealt=%.2f", s.bEnabled, s.bImmortal,
        s.fDamageTaken, s.fDamageDealt);
}

// --- who is a companion ------------------------------------------------------------------------------------------

bool IsCompanionBody(Entity &a_Entity)
{
    if (a_Entity == None || !a_Entity.Party.IsValid())
        return false;
    if (!companionguard::IsProtectedPartyType(
            static_cast<int>(static_cast<gEPartyMemberType>(a_Entity.Party.PartyMemberType))))
        return false;
    Entity Leader = a_Entity.Party.GetPartyLeader();
    return Leader != None && Leader.IsPlayer();
}

unsigned g_uExceptions = 0;

bool IsCompanion(Entity *a_pEntity)
{
    if (!a_pEntity)
        return false;
    __try
    {
        return IsCompanionBody(*a_pEntity);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        if (g_uExceptions++ < 5)
            Log("IsCompanion: exception - treated as 'not a companion'");
        return false;
    }
}

// --- part 1: NPC-vs-NPC damage inside NewBalance's AssessHit -----------------------------------------------------

// Bytes from NewBalance 23.09.2026 (+0x20D93). 0x100 = any byte (absolute addresses: imports and the float).
//   lea ecx,[esp+128h] / call [Entity::IsPlayer] / test al,al / jnz / lea ecx,[esp+80h] / call [Entity::IsPlayer]
//   test al,al / jnz / movd xmm0,ebx / cvtdq2ps xmm0,xmm0 / mulss xmm0,[NPCDamageReductionMultiplicator]
//   cvttss2si ebx,xmm0
// At this point [esp+80h] is the victim Entity, [esp+128h] the attacker Entity, ebx the damage.
unsigned short const PATTERN[] = {
    0x8D, 0x8C, 0x24, 0x28, 0x01, 0x00, 0x00, 0xFF, 0x15, 0x100, 0x100, 0x100, 0x100, 0x84, 0xC0, 0x75, 0x24, 0x8D,
    0x8C, 0x24, 0x80, 0x00, 0x00, 0x00, 0xFF, 0x15, 0x100, 0x100, 0x100, 0x100, 0x84, 0xC0, 0x75, 0x13, 0x66, 0x0F,
    0x6E, 0xC3, 0x0F, 0x5B, 0xC0, 0xF3, 0x0F, 0x59, 0x05, 0x100, 0x100, 0x100, 0x100, 0xF3, 0x0F, 0x2C, 0xD8};
size_t const PATTERN_SIZE = sizeof(PATTERN) / sizeof(PATTERN[0]); // 0x35
size_t const SITE_OFFSET = 0x22;                                  // movd xmm0,ebx
size_t const FLOAT_OPERAND_OFFSET = SITE_OFFSET + 11;             // address in mulss
size_t const SITE_SIZE = PATTERN_SIZE - SITE_OFFSET;              // 19 bytes up to the next instruction

float const *g_pNpcFactor = nullptr; // NewBalance's NPCDamageReductionMultiplicator
GELPVoid g_pReturn = nullptr;        // first instruction after the replaced block
bool g_bDamagePatched = false;

unsigned g_uDealt = 0, g_uTaken = 0, g_uKillBlocks = 0;

int AdjustNpcDamageBody(int a_iDamage, Entity *a_pVictim, Entity *a_pAttacker)
{
    bool bVictim = false, bAttacker = false;
    if (g_Settings.bEnabled)
    {
        bVictim = IsCompanion(a_pVictim);
        bAttacker = IsCompanion(a_pAttacker);
    }
    int iScaled = companionguard::EScaled_None;
    int iResult = companionguard::ScaleNpcDamage(a_iDamage, *g_pNpcFactor, bVictim, bAttacker, g_Settings.bEnabled,
                                                 g_Settings.fDamageTaken, g_Settings.fDamageDealt, &iScaled);
    if (iScaled == companionguard::EScaled_Dealt)
        g_uDealt++;
    else if (iScaled == companionguard::EScaled_Taken)
        g_uTaken++;
    return iResult;
}

int __cdecl AdjustNpcDamage(int a_iDamage, Entity *a_pVictim, Entity *a_pAttacker)
{
    __try
    {
        return AdjustNpcDamageBody(a_iDamage, a_pVictim, a_pAttacker);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        if (g_uExceptions++ < 5)
            Log("damage: exception - original NewBalance value used");
        return static_cast<int>(static_cast<float>(a_iDamage) * *g_pNpcFactor);
    }
}

} // namespace

// Jumped to from NewBalance instead of "movd/cvtdq2ps/mulss/cvttss2si". eax/ecx/edx are free here (NewBalance sets
// them again before use), ebx = damage in and out.
extern "C" __declspec(naked) void CompanionGuard_NpcDamageStub()
{
    __asm {
        lea eax, [esp + 0x128]
        lea ecx, [esp + 0x80]
        push eax
        push ecx
        push ebx
        call AdjustNpcDamage
        add esp, 12
        mov ebx, eax
        jmp dword ptr [g_pReturn]
    }
}

namespace
{

GEU8 *FindPattern(HMODULE a_hModule)
{
    auto pBase = reinterpret_cast<GEU8 *>(a_hModule);
    auto pDos = reinterpret_cast<IMAGE_DOS_HEADER const *>(pBase);
    auto pNt = reinterpret_cast<IMAGE_NT_HEADERS const *>(pBase + pDos->e_lfanew);
    IMAGE_SECTION_HEADER const *pSection = IMAGE_FIRST_SECTION(pNt);
    GEU8 *pFound = nullptr;
    int iCount = 0;
    for (WORD s = 0; s < pNt->FileHeader.NumberOfSections; s++, pSection++)
    {
        if (!(pSection->Characteristics & IMAGE_SCN_MEM_EXECUTE))
            continue;
        GEU8 *p = pBase + pSection->VirtualAddress;
        size_t uSize = pSection->Misc.VirtualSize;
        for (size_t i = 0; i + PATTERN_SIZE <= uSize; i++)
        {
            size_t k = 0;
            while (k < PATTERN_SIZE && (PATTERN[k] == 0x100 || p[i + k] == PATTERN[k]))
                k++;
            if (k == PATTERN_SIZE)
            {
                pFound = p + i;
                iCount++;
            }
        }
    }
    if (iCount != 1)
    {
        Log("damage: pattern found %d times (need exactly 1)", iCount);
        return nullptr;
    }
    return pFound;
}

void PatchNewBalance()
{
    HMODULE hNewBalance = ::GetModuleHandleA("Script_NewBalance.dll");
    if (!hNewBalance)
    {
        Log("damage: Script_NewBalance.dll is not loaded - damage factors off (Immortal still works)");
        return;
    }
    GEU8 *pMatch = FindPattern(hNewBalance);
    if (!pMatch)
    {
        Log("damage: NPC-vs-NPC spot not found in Script_NewBalance.dll (other version?) - damage factors off");
        return;
    }
    GEU8 *pSite = pMatch + SITE_OFFSET;
    g_pNpcFactor = *reinterpret_cast<float const *const *>(pMatch + FLOAT_OPERAND_OFFSET);
    g_pReturn = pSite + SITE_SIZE;

    GEU8 arrCode[SITE_SIZE];
    std::memset(arrCode, 0x90, sizeof(arrCode)); // nop
    arrCode[0] = 0xE9;                           // jmp rel32
    GEI32 iRel = static_cast<GEI32>(reinterpret_cast<GEU8 *>(&CompanionGuard_NpcDamageStub) - (pSite + 5));
    std::memcpy(arrCode + 1, &iRel, 4);

    DWORD dwOld = 0;
    if (!::VirtualProtect(pSite, SITE_SIZE, PAGE_EXECUTE_READWRITE, &dwOld))
    {
        Log("damage: VirtualProtect failed (%lu) - damage factors off", ::GetLastError());
        return;
    }
    std::memcpy(pSite, arrCode, SITE_SIZE);
    ::VirtualProtect(pSite, SITE_SIZE, dwOld, &dwOld);
    ::FlushInstructionCache(::GetCurrentProcess(), pSite, SITE_SIZE);
    g_bDamagePatched = true;
    Log("damage: NewBalance+0x%X patched (NPC-vs-NPC factor %.2f read from NewBalance)",
        static_cast<unsigned>(pSite - reinterpret_cast<GEU8 *>(hNewBalance)), *g_pNpcFactor);
}

// --- part 2: CanBeKilled -----------------------------------------------------------------------------------------

mCFunctionHook Hook_CanBeKilled;

bool SelfIsCompanion(gCScriptProcessingUnit *a_pSPU, GELPVoid a_pSelf)
{
    if (a_pSelf)
        return IsCompanion(static_cast<Entity *>(a_pSelf));
    if (!a_pSPU)
        return false;
    Entity Self(a_pSPU->GetSelfEntity());
    return IsCompanion(&Self);
}

GEInt GE_STDCALL CanBeKilled(gCScriptProcessingUnit *a_pSPU, GELPVoid a_pSelf, GELPVoid a_pOther, GEInt a_iArgs)
{
    GEInt iResult = Hook_CanBeKilled.GetOriginalFunction(&CanBeKilled)(a_pSPU, a_pSelf, a_pOther, a_iArgs);
    if (iResult != 0 && g_Settings.bEnabled && g_Settings.bImmortal && SelfIsCompanion(a_pSPU, a_pSelf))
    {
        g_uKillBlocks++; // the game would allow the kill; the mod says no
        return 0;
    }
    return iResult;
}

// --- part 3: knock-out instead of death ---------------------------------------------------------------------------

unsigned g_uDeadlyBlocks = 0, g_uTaskSwaps = 0, g_uKillCalls = 0, g_uEventLines = 0;

bool Immortal()
{
    return g_Settings.bEnabled && g_Settings.bImmortal;
}

void LogEventBody(char const *a_strWhat, eCEntity *a_pEntity)
{
    Entity E(a_pEntity);
    bCString strName = E.GetName();
    GEInt iHP = E.DamageReceiver.HitPoints;
    Log("guard: %s - %s (HP %d)", strName.GetText() ? strName.GetText() : "?", a_strWhat, iHP);
}

void LogEvent(char const *a_strWhat, eCEntity *a_pEntity)
{
    if (g_uEventLines >= 300)
        return;
    g_uEventLines++;
    __try
    {
        LogEventBody(a_strWhat, a_pEntity);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        Log("guard: %s (details unavailable)", a_strWhat);
    }
}

mCFunctionHook Hook_IsDeadlyDamage;

GEInt GE_STDCALL IsDeadlyDamage(gCScriptProcessingUnit *a_pSPU, GELPVoid a_pSelf, GELPVoid a_pOther, GEInt a_iArgs)
{
    GEInt iResult = Hook_IsDeadlyDamage.GetOriginalFunction(&IsDeadlyDamage)(a_pSPU, a_pSelf, a_pOther, a_iArgs);
    if (iResult != 0 && Immortal() && SelfIsCompanion(a_pSPU, a_pSelf))
    {
        g_uDeadlyBlocks++;
        eCEntity *pEntity = a_pSelf ? static_cast<eCEntity *>(*static_cast<Entity *>(a_pSelf))
                                    : (a_pSPU ? a_pSPU->GetSelfEntity() : nullptr);
        LogEvent("deadly hit turned into knock-out (IsDeadlyDamage=0)", pEntity);
        return 0;
    }
    return iResult;
}

using companionguard::IsDeathTask;

eCEntity *EntityOfRoutine(PSRoutine *a_pRoutine)
{
    __try
    {
        eCEntityPropertySet *pSet = reinterpret_cast<EntityPropertySet *>(a_pRoutine)->m_pEngineEntityPropertySet;
        return pSet ? pSet->GetEntity() : nullptr;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return nullptr;
    }
}

bool EngineEntityIsCompanion(eCEntity *a_pEntity)
{
    if (!a_pEntity)
        return false;
    Entity E(a_pEntity);
    return IsCompanion(&E);
}

// Death of an NPC that is not protected but is with the player (in the player's party of another type, or in a
// follow state). Tells which NPCs the companion check misses.
void LogUnprotectedDeathBody(eCEntity *a_pEntity, GELPCChar a_strTask)
{
    Entity E(a_pEntity);
    if (E == None || !E.NPC.IsValid())
        return;
    int iType = -1;
    bool bPlayerLeads = false;
    if (E.Party.IsValid())
    {
        iType = static_cast<int>(static_cast<gEPartyMemberType>(E.Party.PartyMemberType));
        Entity Leader = E.Party.GetPartyLeader();
        bPlayerLeads = Leader != None && Leader.IsPlayer();
    }
    bCString strState = E.Routine.GetCurrentState();
    GELPCChar pState = strState.GetText() ? strState.GetText() : "";
    if (!bPlayerLeads && !companionguard::IsFollowState(pState))
        return;
    bCString strName = E.GetName();
    Log("guard: NOT PROTECTED %s died (%s): party type %d %s, player leads %d, state %s",
        strName.GetText() ? strName.GetText() : "?", a_strTask ? a_strTask : "?", iType,
        companionguard::PartyTypeName(iType), bPlayerLeads, pState);
}

void LogUnprotectedDeath(eCEntity *a_pEntity, GELPCChar a_strTask)
{
    if (!a_pEntity || g_uEventLines >= 300)
        return;
    __try
    {
        LogUnprotectedDeathBody(a_pEntity, a_strTask);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
    }
}

mCFunctionHook Hook_SetTask;

void GE_STDCALL SetTask(PSRoutine *a_pThis, bCString a_strTask)
{
    if (IsDeathTask(a_strTask.GetText()))
    {
        eCEntity *pEntity = EntityOfRoutine(a_pThis);
        if (Immortal() && EngineEntityIsCompanion(pEntity))
        {
            g_uTaskSwaps++;
            char strWhat[96];
            std::snprintf(strWhat, sizeof(strWhat), "death state %s replaced by ZS_Unconscious", a_strTask.GetText());
            LogEvent(strWhat, pEntity);
            Hook_SetTask.GetOriginalFunction(&SetTask)(a_pThis, bCString("ZS_Unconscious"));
            return;
        }
        LogUnprotectedDeath(pEntity, a_strTask.GetText());
    }
    Hook_SetTask.GetOriginalFunction(&SetTask)(a_pThis, a_strTask);
}

mCFunctionHook Hook_Kill;

void GE_STDCALL Kill(Entity *a_pThis)
{
    if (Immortal() && IsCompanion(a_pThis))
    {
        g_uKillCalls++;
        eCEntity *pEntity = static_cast<eCEntity *>(*a_pThis);
        LogEvent("Entity::Kill blocked, knocked out instead", pEntity);
        a_pThis->Routine.SetTask(bCString("ZS_Unconscious")); // goes through the SetTask hook unchanged
        return;
    }
    Hook_Kill.GetOriginalFunction(&Kill)(a_pThis);
}

bool HookScript(char const *a_strName, mCFunctionHook &a_rHook, gFScript a_funcNew)
{
    gSScript const *pScript = GetScriptAdminExt().GetScript(bCString(a_strName));
    if (!pScript || !pScript->m_funcScript)
    {
        Log("immortal: script function %s not registered", a_strName);
        return false;
    }
    if (!a_rHook.Hook(pScript->m_funcScript, a_funcNew))
    {
        Log("immortal: hook %s FAILED", a_strName);
        return false;
    }
    Log("immortal: %s hooked", a_strName);
    return true;
}

void HookImmortal()
{
    HookScript("CanBeKilled", Hook_CanBeKilled, &CanBeKilled);
    HookScript("IsDeadlyDamage", Hook_IsDeadlyDamage, &IsDeadlyDamage);
    GELPVoid pSetTask = PROC_Script("?SetTask@PSRoutine@@QAEXVbCString@@@Z");
    if (pSetTask && Hook_SetTask.Prepare(pSetTask, &SetTask).ThisCall().Hook())
        Log("immortal: PSRoutine::SetTask hooked");
    else
        Log("immortal: hook PSRoutine::SetTask FAILED");
    GELPVoid pKill = PROC_Script("?Kill@Entity@@QAEXXZ");
    if (pKill && Hook_Kill.Prepare(pKill, &Kill).ThisCall().Hook())
        Log("immortal: Entity::Kill hooked");
    else
        Log("immortal: hook Entity::Kill FAILED");
}

// --- watcher: who is in the party, did a companion die anyway ----------------------------------------------------

struct SWatched
{
    char strName[64];
    bool bDown;      // HP <= 0
    bool bDeadState; // routine state contains "Dead"
    bool bKO;        // routine state contains "Unconscious" or "KO"
};
SWatched g_arrWatched[16];
int g_iWatched = 0;

// Every member of the player's party once per game run (name + party type), protected or not.
companionguard::SSeenNames g_Seen = {};

void LogPartyMemberOnce(Entity &a_Member)
{
    bCString strNameObj = a_Member.GetName();
    GELPCChar pName = strNameObj.GetText() ? strNameObj.GetText() : "?";
    companionguard::ESeen eSeen = companionguard::NoteSeen(g_Seen, pName);
    if (eSeen == companionguard::ESeen_FullFirst)
        Log("party: more than %d members seen - new members are no longer logged", companionguard::SSeenNames::MAX);
    if (eSeen != companionguard::ESeen_New)
        return;
    int iType = a_Member.Party.IsValid() ? static_cast<int>(static_cast<gEPartyMemberType>(a_Member.Party.PartyMemberType)) : -1;
    Log("party: member %s, type %d %s -> %s", pName, iType, companionguard::PartyTypeName(iType),
        companionguard::IsProtectedPartyType(iType) ? "protected" : "not protected");
}

void WatchBody()
{
    Entity Player = Entity::GetPlayer();
    if (Player == None || !Player.Party.IsValid())
        return;
    bTValArray<eCEntity *> arrMembers = Player.Party.GetMembers(GEFalse);
    SWatched arrNow[16];
    int iNow = 0;
    for (GEInt i = 0; i < arrMembers.GetCount() && iNow < 16; i++)
    {
        Entity Member(arrMembers[i]);
        LogPartyMemberOnce(Member);
        if (!IsCompanionBody(Member))
            continue;
        SWatched &w = arrNow[iNow++];
        bCString strNameObj = Member.GetName(); // keep the string alive while it is used
        lstrcpynA(w.strName, strNameObj.GetText() ? strNameObj.GetText() : "?", sizeof(w.strName));
        GEInt iHP = Member.DamageReceiver.HitPoints;
        bCString strState = Member.Routine.GetCurrentState();
        GELPCChar pState = strState.GetText() ? strState.GetText() : "";
        w.bDown = iHP <= 0;
        w.bDeadState = std::strstr(pState, "Dead") != nullptr && std::strstr(pState, "Deadlock") == nullptr;
        w.bKO = std::strstr(pState, "Unconscious") != nullptr || std::strstr(pState, "KO") != nullptr;
        SWatched const *pOld = nullptr;
        for (int k = 0; k < g_iWatched; k++)
            if (!lstrcmpA(g_arrWatched[k].strName, w.strName))
                pOld = &g_arrWatched[k];
        if (!pOld)
            Log("party: companion %s is in the party (HP %d/%d, state %s)", w.strName, iHP,
                static_cast<GEInt>(Member.DamageReceiver.HitPointsMax), pState);
        if (w.bDeadState && !(pOld && pOld->bDeadState))
            Log("party: WARNING companion %s is in death state %s (HP %d)", w.strName, pState, iHP);
        else if (w.bDown && !(pOld && pOld->bDown))
            Log("party: companion %s has HP %d (state %s)", w.strName, iHP, pState);
        if (w.bKO && !(pOld && pOld->bKO))
            Log("party: companion %s knocked out (state %s, HP %d)", w.strName, pState, iHP);
        else if (!w.bKO && pOld && pOld->bKO)
            Log("party: companion %s got up (HP %d)", w.strName, iHP);
    }
    for (int k = 0; k < g_iWatched; k++)
    {
        bool bStill = false;
        for (int n = 0; n < iNow; n++)
            bStill = bStill || !lstrcmpA(arrNow[n].strName, g_arrWatched[k].strName);
        if (!bStill)
            Log("party: companion %s left the party (or died and was removed)", g_arrWatched[k].strName);
    }
    std::memcpy(g_arrWatched, arrNow, sizeof(arrNow));
    g_iWatched = iNow;
}

void Watch()
{
    __try
    {
        WatchBody();
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        if (g_uExceptions++ < 5)
            Log("party: exception in watcher - ignored");
    }
}

// --- frame hook --------------------------------------------------------------------------------------------------

void SyncMenu();
bool g_bMenuRegistered = false;

mCFunctionHook Hook_Process;
bool g_bLateInstallDone = false;

void GE_STDCALL Process(gCSession *a_pThis)
{
    Hook_Process.GetOriginalFunction(&Process)(a_pThis);
    if (g_bMenuRegistered)
        SyncMenu();
    if (!g_bLateInstallDone)
    {
        // All script DLLs (Script_Game with CanBeKilled, Script_NewBalance) are loaded by the first frame.
        g_bLateInstallDone = true;
        PatchNewBalance();
        HookImmortal();
    }
    static DWORD s_dwWatch = 0, s_dwStats = 0;
    static unsigned s_uLastSum = 0;
    DWORD dwNow = ::GetTickCount();
    if (dwNow - s_dwWatch >= 1000)
    {
        s_dwWatch = dwNow;
        Watch();
    }
    if (dwNow - s_dwStats >= 60000)
    {
        s_dwStats = dwNow;
        unsigned uSum = g_uDealt + g_uTaken + g_uKillBlocks + g_uDeadlyBlocks + g_uTaskSwaps + g_uKillCalls;
        if (uSum != s_uLastSum)
        {
            s_uLastSum = uSum;
            Log("stats: hits by companions %u, hits on companions %u, kill checks turned to no %u; deadly hits -> KO %u, "
                "death states replaced %u, Kill calls blocked %u",
                g_uDealt, g_uTaken, g_uKillBlocks, g_uDeadlyBlocks, g_uTaskSwaps, g_uKillCalls);
        }
    }
}

// --- F10 menu ----------------------------------------------------------------------------------------------------

struct SMenuValues
{
    bool bEnabled;
    bool bImmortal;
    float fDamageTaken;
    float fDamageDealt;
} g_MenuValues;

scriptsmenu::SScriptMenuVar g_arrMenuVars[4];
void __cdecl MenuSave();
scriptsmenu::SScriptMenu g_Menu = {"CompanionGuard", &MenuSave, g_arrMenuVars, 4};

// The menu writes into g_MenuValues directly; Process takes them over on every frame.
void SyncMenu()
{
    g_MenuValues.fDamageTaken = ClampFactor(g_MenuValues.fDamageTaken, 2.0f);
    g_MenuValues.fDamageDealt = ClampFactor(g_MenuValues.fDamageDealt, 10.0f);
    g_Settings.bEnabled = g_MenuValues.bEnabled;
    g_Settings.bImmortal = g_MenuValues.bImmortal;
    g_Settings.fDamageTaken = g_MenuValues.fDamageTaken;
    g_Settings.fDamageDealt = g_MenuValues.fDamageDealt;
}

void __cdecl MenuSave()
{
    SyncMenu();
    char strPath[MAX_PATH];
    GetIniPath(strPath);
    char strTaken[16], strDealt[16];
    std::snprintf(strTaken, sizeof(strTaken), "%.2f", g_Settings.fDamageTaken);
    std::snprintf(strDealt, sizeof(strDealt), "%.2f", g_Settings.fDamageDealt);
    bool bOk = strPath[0] != 0;
    bOk = bOk && ::WritePrivateProfileStringA("Main", "Enabled", g_Settings.bEnabled ? "true" : "false", strPath);
    bOk = bOk && ::WritePrivateProfileStringA("Main", "Immortal", g_Settings.bImmortal ? "true" : "false", strPath);
    bOk = bOk && ::WritePrivateProfileStringA("Main", "DamageTaken", strTaken, strPath);
    bOk = bOk && ::WritePrivateProfileStringA("Main", "DamageDealt", strDealt, strPath);
    if (bOk)
        Log("menu: saved Enabled=%d Immortal=%d DamageTaken=%s DamageDealt=%s", g_Settings.bEnabled,
            g_Settings.bImmortal, strTaken, strDealt);
    else
        Log("menu: saving FAILED (error %lu) - values stay active until the game is closed", ::GetLastError());
}

void RegisterMenu()
{
    g_MenuValues = {g_Settings.bEnabled, g_Settings.bImmortal, g_Settings.fDamageTaken, g_Settings.fDamageDealt};
    scriptsmenu::SScriptMenuVar const arrVars[4] = {
        {"Companion bonuses on", scriptsmenu::EVarType_Bool, &g_MenuValues.bEnabled, 0, 0, 0, nullptr},
        {"Companions cannot die", scriptsmenu::EVarType_Bool, &g_MenuValues.bImmortal, 0, 0, 0, nullptr},
        {"Damage taken by companions (x)", scriptsmenu::EVarType_Float, &g_MenuValues.fDamageTaken, 0.0f, 2.0f, 0.05f,
         nullptr},
        {"Damage dealt by companions (x)", scriptsmenu::EVarType_Float, &g_MenuValues.fDamageDealt, 0.0f, 10.0f, 0.1f,
         nullptr},
    };
    for (int i = 0; i < 4; i++)
        g_arrMenuVars[i] = arrVars[i];
    if (::GetFileAttributesA("scripts\\Script_ScriptsMenu.dll") == INVALID_FILE_ATTRIBUTES)
    {
        Log("menu: Script_ScriptsMenu.dll not installed - no page in the scripts menu (F10)");
        return;
    }
    GetScriptAdmin().LoadScriptDLL("Script_ScriptsMenu.dll");
    HMODULE hMenu = ::GetModuleHandleA("Script_ScriptsMenu.dll");
    auto pRegister =
        hMenu ? reinterpret_cast<scriptsmenu::FRegisterScriptMenu>(::GetProcAddress(hMenu, "RegisterScriptMenu"))
              : nullptr;
    if (!pRegister)
    {
        Log("menu: Script_ScriptsMenu.dll has no RegisterScriptMenu - no page in the scripts menu");
        return;
    }
    pRegister(&g_Menu);
    g_bMenuRegistered = true;
    Log("menu: page 'CompanionGuard' registered in the scripts menu (F10)");
}

void Install()
{
    ReadSettings();
    GELPVoid pTarget = ::GetModuleHandleA("Game.dll") ? PROC_Game("?Process@gCSession@@UAEXXZ") : nullptr;
    if (!pTarget || !Hook_Process.Prepare(pTarget, &Process).ThisCall().Hook())
    {
        Log("install: hook gCSession::Process FAILED - mod disabled");
        return;
    }
    Log("install: ok - NewBalance patch and CanBeKilled hook follow on the first frame");
    RegisterMenu();
}

} // namespace

extern "C" __declspec(dllexport) gSScriptInit const *GE_STDCALL ScriptInit(void)
{
    g_pLog = std::fopen("CompanionGuard.log", "w");
    Log("Script_CompanionGuard " CG_VERSION_STRING);
    Install();
    static gSScriptInit s_ScriptInit;
    return &s_ScriptInit;
}

BOOL APIENTRY DllMain(HMODULE hModule, DWORD dwReason, LPVOID)
{
    if (dwReason == DLL_PROCESS_ATTACH)
        ::DisableThreadLibraryCalls(hModule);
    else if (dwReason == DLL_PROCESS_DETACH && g_bMenuRegistered)
    {
        HMODULE hMenu = ::GetModuleHandleA("Script_ScriptsMenu.dll");
        auto pUnregister =
            hMenu ? reinterpret_cast<scriptsmenu::FUnregisterScriptMenu>(::GetProcAddress(hMenu, "UnregisterScriptMenu"))
                  : nullptr;
        if (pUnregister)
            pUnregister(g_Menu.pName);
    }
    return TRUE;
}
