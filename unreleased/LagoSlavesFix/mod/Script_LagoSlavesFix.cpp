// Script_LagoSlavesFix.dll - makes the quest "Slaves for Lago" (Sancho_Slaves) completable.
//
// How the game does it (Script_Game.dll, Infos.m18):
//   OnEnterArea sets the GameEvent "Emaciated_Ready" when the NPC Lago_Slave_03 ("Emaciated slave") enters the
//   zone Nav_Zone_Lago_Stollen; OnLeaveArea clears it again. The handing-in dialogue of that slave (FILLER400)
//   needs CondPlayerKnows=Emaciated_Ready and CondOwnerNearEntity=FP_Lago_Stollen. If the enter-area event never
//   fires, the dialogue never appears and the quest is stuck.
//
// What this mod does:
//   When a dialogue with Lago_Slave_03 starts while the quest Sancho_Slaves is running, it sets "Emaciated_Ready"
//   before the game builds the reply list. 1.1: it also removes, in memory only, the condition
//   "slave near FP_Lago_Stollen" from the slave's quest dialogues: the escorted slave often stops 25-40 m away
//   from that point (seen in the log). The files are not changed. Nothing else is touched.
//
// Only exported Game.dll / Script.dll functions are used. Log: LagoSlavesFix.log in the game folder.

#include <g3sdk/Game.h>
#include <g3sdk/Script.h>
#include <g3sdk/util/Hook.h>
#include <g3sdk/util/Memory.h>
#include <g3sdk/util/Util.h>

#include <cstdarg>
#include <cstdio>
#include <cstring>

#include "Version.h"

namespace
{

char const *const SLAVE = "Lago_Slave_03";
char const *const QUEST = "Sancho_Slaves";
char const *const EVENT = "Emaciated_Ready";
char const *const POINT = "FP_Lago_Stollen";

FILE *g_pLog = nullptr;
GEBool g_bInstalled = GEFalse;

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

GEBool IsSlave(eCEntity &a_Entity)
{
    bCString strName = Entity(&a_Entity).GetName();
    GELPCChar p = strName.GetText();
    return p && std::strcmp(p, SLAVE) == 0;
}

void CheckBody(gCInfoManager_PS *a_pMgr, eCEntity &a_Self, eCEntity &a_Other)
{
    if (!IsSlave(a_Self) && !IsSlave(a_Other))
        return;

    gCQuestManager_PS *pQuests = a_pMgr->GetQuestManager();
    gCQuest_PS *pQuest = pQuests ? pQuests->GetQuest(bCString(QUEST)) : nullptr;
    if (!pQuest)
    {
        Log("dialogue with %s: quest %s not found - nothing done", SLAVE, QUEST);
        return;
    }
    GEInt iStatus = static_cast<GEInt>(static_cast<gEQuestStatus>(pQuest->Status));

    Entity Slave = Entity::GetEntity(bCString(SLAVE));
    Entity Point = Entity::GetEntity(bCString(POINT));
    GEFloat fDist = -1.0f;
    if (Slave != None && Point != None)
        fDist = Slave.GetDistanceTo(Point) / 100.0f;

    if (iStatus != gEQuestStatus_Running)
    {
        Log("dialogue with %s: quest status %d (not running) - nothing done; slave-to-mine distance %.1f m", SLAVE,
            iStatus, fDist);
        return;
    }

    Entity Player = Entity::GetPlayer();
    GEBool bWasSet = Player.PlayerMemory.IsSetGameEvent(bCString(EVENT));
    if (!bWasSet)
        Player.PlayerMemory.SetGameEvent(bCString(EVENT));
    Log("dialogue with %s: quest running, %s %s; slave-to-mine distance %.1f m", SLAVE, EVENT,
        bWasSet ? "was already set" : "SET", fDist);

    // 1.1: the slave's quest dialogues also need "owner near FP_Lago_Stollen", which the escort often cannot
    // reach. Drop that condition in memory (the files are not changed; it comes back after a restart).
    bTPtrArray<gCInfo_PS *> const &arrInfos = a_pMgr->GetInfos();
    for (GEInt i = 0; i < arrInfos.GetCount(); i++)
    {
        gCInfo_PS *pInfo = arrInfos[i];
        if (!pInfo)
            continue;
        GELPCChar strOwner = pInfo->Owner.GetText();
        GELPCChar strQuest = pInfo->Quest.GetText();
        GELPCChar strNear = pInfo->ConditionOwnerNearEntity.GetText();
        if (!strOwner || !strQuest || !strNear || !*strNear)
            continue;
        if (std::strcmp(strOwner, SLAVE) != 0 || std::strcmp(strQuest, QUEST) != 0)
            continue;
        GELPCChar strName = pInfo->Name.GetText();
        Log("  info %s: condition 'owner near %s' removed", strName ? strName : "?", strNear);
        pInfo->ConditionOwnerNearEntity = bCString("");
    }
}

void Check(gCInfoManager_PS *a_pMgr, eCEntity &a_Self, eCEntity &a_Other)
{
    __try
    {
        CheckBody(a_pMgr, a_Self, a_Other);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        static int s_iCount = 0;
        if (s_iCount++ < 5)
            Log("check: exception - ignored");
    }
}

mCFunctionHook Hook_StartInfoManager;
GEBool GE_STDCALL StartInfoManager(gCInfoManager_PS *a_pThis, eCEntity &a_Self, eCEntity &a_Other)
{
    if (g_bInstalled)
        Check(a_pThis, a_Self, a_Other);
    return Hook_StartInfoManager.GetOriginalFunction(&StartInfoManager)(a_pThis, a_Self, a_Other);
}

void Install()
{
    if (!::GetModuleHandleA("Game.dll"))
    {
        Log("install: Game.dll not loaded - mod disabled");
        return;
    }
    GELPCChar strMangled = "?StartInfoManager@gCInfoManager_PS@@QAE_NAAVeCEntity@@0@Z";
    GELPVoid pTarget = PROC_Game(strMangled);
    if (!pTarget)
    {
        Log("install: export gCInfoManager_PS::StartInfoManager not found - mod disabled");
        return;
    }
    if (!Hook_StartInfoManager.Prepare(pTarget, &StartInfoManager).ThisCall().Hook())
    {
        Log("install: hook StartInfoManager FAILED - mod disabled");
        return;
    }
    g_bInstalled = GETrue;
    Log("install: ok - waiting for a dialogue with %s", SLAVE);
}

} // namespace

extern "C" __declspec(dllexport) gSScriptInit const *GE_STDCALL ScriptInit(void)
{
    g_pLog = std::fopen("LagoSlavesFix.log", "w");
    Log("Script_LagoSlavesFix " LSF_VERSION_STRING);
    Install();
    static gSScriptInit s_ScriptInit;
    return &s_ScriptInit;
}

BOOL APIENTRY DllMain(HMODULE hModule, DWORD dwReason, LPVOID)
{
    if (dwReason == DLL_PROCESS_ATTACH)
        ::DisableThreadLibraryCalls(hModule);
    return TRUE;
}
