// Script_KnightFactionFix.dll - the Wandering Knight in Nordmar (ARP mod) stops attacking the ogre Grobok.
//
// Why: the ARP mod gives the NPC Knight_Erant_Nordmar the political alignment Citizen (10). Grobok (CNQ, Fire clan
// village) is an ogre with alignment Nrd. For a Citizen an ogre is an enemy (AttackReason Enemy), so the knight
// attacks Grobok as soon as he sees him, and the Nordmar warriors join in.
//
// What this mod does: about every two seconds it looks up the entity "Knight_Erant_Nordmar". If he exists and his
// alignment is not Nrd, it sets it to Nrd (same faction as Grobok and the village). Nothing else is touched.
// The value is stored in the next save, so after one save with the fix the DLL can be removed.
//
// Only exported Game.dll / Script.dll functions are used. Log: KnightFactionFix.log in the game folder.

#include <g3sdk/Game.h>
#include <g3sdk/Script.h>
#include <g3sdk/util/Hook.h>
#include <g3sdk/util/Memory.h>
#include <g3sdk/util/Util.h>

#include <cstdarg>
#include <cstdio>

#include "Version.h"

namespace
{

char const *const KNIGHT = "Knight_Erant_Nordmar";
char const *const OGRE = "Grobok";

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

GEInt g_iLastSeen = -1; // last alignment logged, to keep the log short

void CheckBody()
{
    Entity Knight = Entity::GetEntity(bCString(KNIGHT));
    if (Knight == None || !Knight.NPC.IsValid())
        return;

    GEInt iOld = static_cast<GEInt>(static_cast<gEPoliticalAlignment>(Knight.NPC.PoliticalAlignment));
    if (iOld == gEPoliticalAlignment_Nrd)
    {
        if (g_iLastSeen != iOld)
            Log("%s found, alignment already Nrd (2) - nothing to do", KNIGHT);
        g_iLastSeen = iOld;
        return;
    }

    Knight.NPC.PoliticalAlignment = gEPoliticalAlignment_Nrd;
    GEInt iNew = static_cast<GEInt>(static_cast<gEPoliticalAlignment>(Knight.NPC.PoliticalAlignment));

    GEFloat fDist = -1.0f;
    GEInt iOgre = -1;
    Entity Ogre = Entity::GetEntity(bCString(OGRE));
    if (Ogre != None)
    {
        fDist = Knight.GetDistanceTo(Ogre) / 100.0f;
        if (Ogre.NPC.IsValid())
            iOgre = static_cast<GEInt>(static_cast<gEPoliticalAlignment>(Ogre.NPC.PoliticalAlignment));
    }
    Log("%s: alignment %d -> %d (%s); %s alignment %d, distance %.1f m", KNIGHT, iOld, iNew,
        iNew == gEPoliticalAlignment_Nrd ? "OK" : "FAILED", OGRE, iOgre, fDist);
    g_iLastSeen = iNew;
}

void Check()
{
    __try
    {
        CheckBody();
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        static int s_iCount = 0;
        if (s_iCount++ < 5)
            Log("check: exception - ignored");
    }
}

// gCSession::Process runs every frame; the check runs about every two seconds.
mCFunctionHook Hook_Process;
void GE_STDCALL Process(gCSession *a_pThis)
{
    Hook_Process.GetOriginalFunction(&Process)(a_pThis);
    static DWORD s_dwLast = 0;
    DWORD dwNow = ::GetTickCount();
    if (dwNow - s_dwLast >= 2000)
    {
        s_dwLast = dwNow;
        Check();
    }
}

void Install()
{
    GELPVoid pTarget = ::GetModuleHandleA("Game.dll") ? PROC_Game("?Process@gCSession@@UAEXXZ") : nullptr;
    if (!pTarget || !Hook_Process.Prepare(pTarget, &Process).ThisCall().Hook())
    {
        Log("install: hook gCSession::Process FAILED - mod disabled");
        return;
    }
    Log("install: ok - waiting for %s", KNIGHT);
}

} // namespace

extern "C" __declspec(dllexport) gSScriptInit const *GE_STDCALL ScriptInit(void)
{
    g_pLog = std::fopen("KnightFactionFix.log", "w");
    Log("Script_KnightFactionFix " KFF_VERSION_STRING);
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
