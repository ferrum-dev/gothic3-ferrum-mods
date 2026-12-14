// Script_QuestMarkersDiag.dll - read-only diagnostics for the QuestMarkers mod.
//
// Answers four questions in QuestMarkersDiag.log (game folder, the previous run is kept as QuestMarkersDiag.prev.log):
//   Q1  can NPCs far from the player be found by name (gCInfo_PS::GetEntity), and where are they?
//   Q2  does the engine set a quest to Success by itself when its goal is reached (outside of dialogs)?
//   Q3  is gCInfo_PS::IsAvailable() safe and cheap for infos of far NPCs?
//   Q4  how many quests are running / done right now, and how many quests can be taken?
//
// Nothing in the game is changed: no writes to game memory, no drawing. One hook only: gCSession::Process
// (the same as KnightFactionFix), so every engine call runs on the game thread.
//
// Every read of engine memory goes through a Safe* function: __try around it, plain data out (strings are copied into
// fixed buffers), no C++ objects with destructors inside. The std containers are filled only from that plain data, so
// an access violation can never leave a container half-built (the DLL is compiled without /EH: SEH does not run
// destructors). Exceptions are counted by CBreaker: too many in IsAvailable -> it is no longer called; too many in
// total -> the diagnostics stop for the session.
//
// 1.1.0: state is reset when a save is loaded (1.0.0 compared the new save with the old one and logged the
// difference as status changes); dialog state is sampled every frame ("right after a dialog" instead of a false
// "OUTSIDE dialog"); no write past the line buffer; turn-in / giver / talk rules as in QuestMarkers 1.7.
// The logic without engine calls is in QuestMarkersDiagLogic.h (tested by tests\QuestMarkersDiagLogicTest.cpp).

#include <g3sdk/Game.h>
#include <g3sdk/Script.h>
#include <g3sdk/util/Hook.h>
#include <g3sdk/util/Memory.h>
#include <g3sdk/util/Util.h>

#include "QuestMarkersDiagLogic.h"

#include <cctype>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <map>
#include <string>
#include <unordered_map>
#include <vector>

#define QMD_VERSION "1.1.0"

using namespace questmarkersdiag;

// the logic header uses its own numbers for the engine enums: they must match the SDK
static_assert(ECond_Open == gEInfoCondType_Open && ECond_Activator == gEInfoCondType_Activator &&
                  ECond_Running == gEInfoCondType_Running && ECond_Delivery == gEInfoCondType_Delivery &&
                  ECond_PartDelivery == gEInfoCondType_PartDelivery && ECond_Success == gEInfoCondType_Success &&
                  ECond_Ready == gEInfoCondType_Ready,
              "gEInfoCondType numbers differ from QuestMarkersDiagLogic.h");
static_assert(EStatus_Open == gEQuestStatus_Open && EStatus_Running == gEQuestStatus_Running &&
                  EStatus_Success == gEQuestStatus_Success,
              "gEQuestStatus numbers differ from QuestMarkersDiagLogic.h");

namespace
{

// --- log -----------------------------------------------------------------------------------------------------------

FILE *g_pLog = nullptr;

void Log(char const *a_strFormat, ...)
{
    if (!g_pLog)
        return;
    SYSTEMTIME t;
    ::GetLocalTime(&t);
    std::fprintf(g_pLog, "%02d:%02d:%02d.%03d  ", t.wHour, t.wMinute, t.wSecond, t.wMilliseconds);
    va_list args;
    va_start(args, a_strFormat);
    std::vfprintf(g_pLog, a_strFormat, args);
    va_end(args);
    std::fputc('\n', g_pLog);
    std::fflush(g_pLog);
}

// --- names ---------------------------------------------------------------------------------------------------------

char const *StatusName(GEInt s)
{
    static char const *const names[] = {"Open", "Running", "Success", "Failed", "Obsolete", "Cancelled", "Lost", "Won"};
    return (s >= 0 && s < 8) ? names[s] : "?";
}

char const *TypeName(GEInt t)
{
    static char const *const names[] = {"HasItems", "Report",  "Kill",        "Defeat",  "DriveAway",
                                        "Arena",    "BringNpc", "FollowNpc",  "EnterArea", "Type9",
                                        "FreeEnclave", "Plunder", "Sparring", "SpellCast"};
    return (t >= 0 && t < 14) ? names[t] : "?";
}

char const *CondName(GEInt c)
{
    static char const *const names[] = {"Crime",     "Fight",   "Hello",      "General",      "Overtime", "Open",
                                        "Activator", "Running", "Delivery",   "PartDelivery", "Success",  "DoCancel",
                                        "Failed",    "Cancelled", "Join",     "Dismiss",      "Teach",    "Trade",
                                        "PickPocket", "Ready",  "Lost",       "Reactivator",  "Won"};
    return (c >= 0 && c < 23) ? names[c] : "other";
}

std::string Lower(char const *a_str)
{
    std::string s(a_str ? a_str : "");
    for (char &c : s)
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

// --- exceptions ----------------------------------------------------------------------------------------------------

CBreaker g_Breaker; // 20 in IsAvailable -> IsAvailable off; 50 in total -> everything off

void NoteException(char const *a_strWhere, EExceptionKind a_eKind)
{
    GEBool bAvailWasOff = g_Breaker.AvailOff(), bAllWasOff = g_Breaker.AllOff();
    if (g_Breaker.Note(a_eKind))
        Log("!!! exception in %s (#%u)", a_strWhere, g_Breaker.Total());
    if (!bAvailWasOff && g_Breaker.AvailOff())
        Log("!!! %u exceptions in IsAvailable: it is no longer called in this session", g_Breaker.Avail());
    if (!bAllWasOff && g_Breaker.AllOff())
        Log("!!! %u exceptions in total: diagnostics stopped for this session", g_Breaker.Total());
}

// --- guarded engine reads (plain data only: no destructors inside __try) -------------------------------------------

// copies an engine string into a fixed buffer; call only inside __try
void CopyText(char *a_pDst, GEU32 a_uSize, char const *a_strSrc)
{
    GEU32 i = 0;
    if (a_strSrc)
        for (; i + 1 < a_uSize && a_strSrc[i]; ++i)
            a_pDst[i] = a_strSrc[i];
    a_pDst[i] = '\0';
}

struct SQuestRaw
{
    gCQuest_PS *pQuest;
    char szName[128];
    char szFolder[128];
    GEInt iStatus;
    GEInt iType;
    GEU32 uXP;
};

// returns GEFalse for an empty slot or on exception
GEBool SafeReadQuestAt(bTObjArray<bTAutoPOSmartPtr<gCQuest_PS>> &a_arr, GEInt a_i, SQuestRaw *a_pOut)
{
    __try
    {
        gCQuest_PS *pQuest = static_cast<gCQuest_PS *>(a_arr[a_i]);
        if (!pQuest)
            return GEFalse;
        a_pOut->pQuest = pQuest;
        CopyText(a_pOut->szName, sizeof(a_pOut->szName), pQuest->GetName().GetText());
        CopyText(a_pOut->szFolder, sizeof(a_pOut->szFolder), pQuest->GetFolder().GetText());
        a_pOut->iStatus = static_cast<GEInt>(static_cast<gEQuestStatus>(pQuest->GetStatus()));
        a_pOut->iType = static_cast<GEInt>(static_cast<gEQuestType>(pQuest->GetType()));
        a_pOut->uXP = pQuest->GetExperiencePoints();
        return GETrue;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        NoteException("quest read", EExc_Other);
        return GEFalse;
    }
}

struct SInfoRaw
{
    gCInfo_PS *pInfo;
    bCString const *pOwner; // the info's own member, valid while the info lives (this frame)
    char szQuest[128];
    char szOwner[128];
    GEInt iCond;
    GEBool bGiven;
    GEBool bPerm;
};

GEBool SafeReadInfoAt(bTPtrArray<gCInfo_PS *> &a_arr, GEInt a_i, SInfoRaw *a_pOut)
{
    __try
    {
        gCInfo_PS *pInfo = a_arr[a_i];
        if (!pInfo)
            return GEFalse;
        a_pOut->pInfo = pInfo;
        a_pOut->pOwner = &pInfo->GetOwner();
        CopyText(a_pOut->szQuest, sizeof(a_pOut->szQuest), pInfo->GetQuest().GetText());
        CopyText(a_pOut->szOwner, sizeof(a_pOut->szOwner), pInfo->GetOwner().GetText());
        a_pOut->iCond = static_cast<GEInt>(static_cast<gEInfoCondType>(pInfo->GetConditionType()));
        a_pOut->bGiven = pInfo->GetInfoGiven();
        a_pOut->bPerm = pInfo->GetPermanent();
        return GETrue;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        NoteException("info read", EExc_Other);
        return GEFalse;
    }
}

// returns 1 / 0, or -1 on exception / switched off
GEInt SafeIsAvailable(gCInfo_PS const *a_pInfo)
{
    if (g_Breaker.AvailOff())
        return -1;
    __try
    {
        return a_pInfo->IsAvailable() ? 1 : 0;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        NoteException("gCInfo_PS::IsAvailable", EExc_IsAvailable);
        return -1;
    }
}

struct SEntityInfo
{
    GEBool bCallOk;
    GEBool bFound;
    GEBool bEnabled;
    GEBool bProcessRange; // HasProcessingRangeEntered
    GEBool bCachedIn;
    GEBool bDead;
    GEFloat fX, fY, fZ;
};

void SafeEntity(gCInfo_PS const *a_pAnyInfo, bCString const *a_pName, SEntityInfo *a_pOut)
{
    a_pOut->bCallOk = GEFalse;
    a_pOut->bFound = GEFalse;
    __try
    {
        eCEntity *pEntity = gCInfo_PS::GetEntity(*a_pName);
        a_pOut->bCallOk = GETrue;
        if (!pEntity)
            return;
        a_pOut->bFound = GETrue;
        bCVector const &Pos = pEntity->GetWorldPosition();
        a_pOut->fX = Pos.GetX();
        a_pOut->fY = Pos.GetY();
        a_pOut->fZ = Pos.GetZ();
        a_pOut->bEnabled = pEntity->IsEnabled();
        a_pOut->bProcessRange = pEntity->HasProcessingRangeEntered();
        a_pOut->bCachedIn = pEntity->IsCachedIn();
        a_pOut->bDead = a_pAnyInfo->IsDead(pEntity);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        NoteException("GetEntity / entity read", EExc_Other);
    }
}

GEBool SafePlayerPos(GEFloat *a_pX, GEFloat *a_pY, GEFloat *a_pZ)
{
    __try
    {
        eCEntity *pPlayer = gCInfo_PS::GetPlayer();
        if (!pPlayer)
            return GEFalse;
        bCVector const &Pos = pPlayer->GetWorldPosition();
        *a_pX = Pos.GetX();
        *a_pY = Pos.GetY();
        *a_pZ = Pos.GetZ();
        return GETrue;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        NoteException("GetPlayer", EExc_Other);
        return GEFalse;
    }
}

GEBool SafeDialogRunning(gCInfoManager_PS *a_pIM)
{
    __try
    {
        return a_pIM->GetIsRunning();
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        NoteException("InfoManager IsRunning", EExc_Other);
        return GETrue; // treat as busy
    }
}

// world present: quest manager with quests, info manager, player; also returns the counts for the log
GEBool SafeWorld(gCQuestManager_PS **a_ppQM, gCInfoManager_PS **a_ppIM, GEInt *a_pQuests, GEInt *a_pInfos)
{
    __try
    {
        *a_ppQM = gCQuestManager_PS::GetInstance();
        *a_ppIM = gCInfoManager_PS::GetInstance();
        if (!*a_ppQM || !*a_ppIM)
            return GEFalse;
        *a_pQuests = (*a_ppQM)->AccessQuests().GetCount();
        *a_pInfos = (*a_ppIM)->AccessInfos().GetCount();
        return *a_pQuests > 0 && gCInfo_PS::GetPlayer() != nullptr;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        NoteException("world check", EExc_Other);
        return GEFalse;
    }
}

// --- timing --------------------------------------------------------------------------------------------------------

double Ms(LARGE_INTEGER const &a, LARGE_INTEGER const &b)
{
    static LARGE_INTEGER s_Freq = {};
    if (!s_Freq.QuadPart)
        ::QueryPerformanceFrequency(&s_Freq);
    return 1000.0 * static_cast<double>(b.QuadPart - a.QuadPart) / static_cast<double>(s_Freq.QuadPart);
}

struct SAvailTimer
{
    GEInt iCalls = 0;
    double dSum = 0, dMax = 0;

    GEInt Call(gCInfo_PS const *a_pInfo)
    {
        LARGE_INTEGER a, b;
        ::QueryPerformanceCounter(&a);
        GEInt iAvail = SafeIsAvailable(a_pInfo);
        ::QueryPerformanceCounter(&b);
        double d = Ms(a, b);
        dSum += d;
        if (d > dMax)
            dMax = d;
        ++iCalls;
        return iAvail;
    }
};

// --- state (all of it is reset when the world appears again: a save was loaded) ------------------------------------

CReadyGate g_Ready;
CDialogClock g_Dialog;
CStatusTracker g_Status;                                         // quest (lower) -> last status seen
std::unordered_map<std::string, std::string> g_mapLastSignature; // quest (lower) -> signature of the logged line
std::map<std::string, std::string> g_mapLastGivers;               // giver line set, for change detection
GEU32 g_uSnapshot = 0;
GEBool g_bSnapSinceReady = GEFalse;
DWORD g_dwLastSnap = 0;

void ResetState()
{
    g_Status.Reset();
    g_mapLastSignature.clear();
    g_mapLastGivers.clear();
    g_Dialog.Reset();
    g_bSnapSinceReady = GEFalse;
}

// --- status watcher (every second): answers Q2 ---------------------------------------------------------------------

void WatchStatuses(gCQuestManager_PS *a_pQM, EDialogContext a_eContext)
{
    bTObjArray<bTAutoPOSmartPtr<gCQuest_PS>> &arrQuests = a_pQM->AccessQuests();
    GEInt iChanges = 0;
    GEInt iCount = arrQuests.GetCount();
    for (GEInt i = 0; i < iCount; ++i)
    {
        SQuestRaw Q;
        if (!SafeReadQuestAt(arrQuests, i, &Q))
            continue;
        int iFrom = 0;
        if (!g_Status.Observe(Lower(Q.szName), Q.iStatus, &iFrom))
            continue;
        if (++iChanges <= 50)
            Log("status: %s  %s -> %s  (%s, %s)", Q.szName, StatusName(iFrom), StatusName(Q.iStatus), TypeName(Q.iType),
                DialogContextName(a_eContext));
    }
    if (iChanges > 50)
        Log("status: ... %d changes in one second (a save loaded without a pause?)", iChanges);
}

// --- snapshot (every 15 s): answers Q1, Q3, Q4 ----------------------------------------------------------------------

struct SCandidate
{
    gCInfo_PS *pInfo;
    bCString const *pOwner;
    std::string strOwner; // original case, for the log
    GEInt iCond;
    GEBool bGiven;
    GEBool bPerm;
};

void Snapshot(gCQuestManager_PS *a_pQM, gCInfoManager_PS *a_pIM)
{
    LARGE_INTEGER tStart, tIndex, tEnd;
    ::QueryPerformanceCounter(&tStart);
    ++g_uSnapshot;

    GEFloat fPX = 0, fPY = 0, fPZ = 0;
    GEBool bPlayer = SafePlayerPos(&fPX, &fPY, &fPZ);

    // index: quest (lower) -> turn-in / giver / talk candidates
    bTPtrArray<gCInfo_PS *> &arrInfos = a_pIM->AccessInfos();
    std::unordered_map<std::string, std::vector<SCandidate>> mapTurnIn, mapGive, mapTalk;
    GEInt iQuestInfos = 0;
    GEInt iInfoCount = arrInfos.GetCount();
    for (GEInt i = 0; i < iInfoCount; ++i)
    {
        SInfoRaw R;
        if (!SafeReadInfoAt(arrInfos, i, &R) || !R.szQuest[0])
            continue;
        ++iQuestInfos;
        if (IsWorldOwner(Lower(R.szOwner)))
            continue;
        ERole eRole = Classify(R.iCond);
        if (eRole == ERole_None)
            continue;
        auto &map = eRole == ERole_TurnIn ? mapTurnIn : (eRole == ERole_Give ? mapGive : mapTalk);
        map[Lower(R.szQuest)].push_back({R.pInfo, R.pOwner, R.szOwner, R.iCond, R.bGiven, R.bPerm});
    }
    ::QueryPerformanceCounter(&tIndex);

    bTObjArray<bTAutoPOSmartPtr<gCQuest_PS>> &arrQuests = a_pQM->AccessQuests();
    GEInt arrStatus[8] = {};
    GEInt iGreen = 0, iYellow = 0, iTalk = 0, iNone = 0, iSuccessNoAvail = 0, iEntityCalls = 0;
    GEInt iFound = 0, iNotFound = 0, iFar = 0, iFarAvail = 0, iGiverAvail = 0;
    SAvailTimer Avail;
    std::map<std::string, std::string> mapGivers;

    GEInt iQuestCount = arrQuests.GetCount();
    for (GEInt i = 0; i < iQuestCount; ++i)
    {
        SQuestRaw Q;
        if (!SafeReadQuestAt(arrQuests, i, &Q))
            continue;
        if (Q.iStatus >= 0 && Q.iStatus < 8)
            ++arrStatus[Q.iStatus];
        std::string strKey = Lower(Q.szName);

        // quests that can be taken (only Open quests)
        if (Q.iStatus == EStatus_Open)
        {
            auto itG = mapGive.find(strKey);
            if (itG == mapGive.end())
                continue;
            for (SCandidate const &c : itG->second)
            {
                if (SkipGiver(c.bGiven != GEFalse, c.bPerm != GEFalse))
                    continue;
                if (Avail.Call(c.pInfo) != 1)
                    continue;
                ++iGiverAvail;
                mapGivers[strKey + "|" + c.strOwner] = std::string(Q.szName) + " <- " + c.strOwner + " [" +
                                                       CondName(c.iCond) + "] " + Q.szFolder;
            }
            continue;
        }
        if (Q.iStatus != EStatus_Running && Q.iStatus != EStatus_Success)
            continue;

        // running / success quests: turn-in candidates
        char szLine[2048], szSig[2048];
        int iLen = SafeAppend(szLine, sizeof(szLine), 0, "%s [%s, %s, %u XP, %s]:", Q.szName, StatusName(Q.iStatus),
                              TypeName(Q.iType), Q.uXP, Q.szFolder);
        int iSigLen = SafeAppend(szSig, sizeof(szSig), 0, "%s", szLine);
        auto itT = mapTurnIn.find(strKey);
        GEBool bAnyAvail = GEFalse;
        GEInt iCands = 0;
        if (itT != mapTurnIn.end())
        {
            for (SCandidate const &c : itT->second)
            {
                if (SkipTurnIn(c.iCond, c.bGiven != GEFalse, c.bPerm != GEFalse, Q.iStatus))
                    continue;
                ++iCands;
                GEInt iAvail = Avail.Call(c.pInfo);
                if (iAvail == 1)
                    bAnyAvail = GETrue;

                SEntityInfo E = {};
                SafeEntity(c.pInfo, c.pOwner, &E);
                ++iEntityCalls;
                GEFloat fDist = -1;
                if (E.bFound)
                {
                    ++iFound;
                    if (bPlayer)
                    {
                        GEFloat dx = E.fX - fPX, dy = E.fY - fPY, dz = E.fZ - fPZ;
                        fDist = std::sqrt(dx * dx + dy * dy + dz * dz) / 100.0f; // metres
                    }
                    if (fDist > 300.0f)
                    {
                        ++iFar;
                        if (iAvail == 1)
                            ++iFarAvail;
                    }
                }
                else
                    ++iNotFound;

                SCandidateView V = {c.strOwner.c_str(), CondName(c.iCond), iAvail,    E.bCallOk != GEFalse,
                                    E.bFound != GEFalse, E.fX,            E.fY,      E.fZ,
                                    fDist,               E.bEnabled != GEFalse, E.bProcessRange != GEFalse,
                                    E.bCachedIn != GEFalse, E.bDead != GEFalse};
                AppendCandidate(szLine, sizeof(szLine), &iLen, szSig, sizeof(szSig), &iSigLen, V);
            }
        }
        char const *strTag;
        if (iCands > 0)
        {
            strTag = bAnyAvail ? "[READY] " : "[wait]  ";
            ++(bAnyAvail ? iGreen : iYellow);
            if (Q.iStatus == EStatus_Success && !bAnyAvail)
                ++iSuccessNoAvail;
        }
        else
        {
            // nobody to turn in to: are there talks about the running quest (QuestMarkers 1.7 shows them)?
            GEInt iTalks = 0, iTalksAvail = 0;
            auto itK = mapTalk.find(strKey);
            if (itK != mapTalk.end())
                for (SCandidate const &c : itK->second)
                {
                    if (SkipGiver(c.bGiven != GEFalse, c.bPerm != GEFalse))
                        continue;
                    ++iTalks;
                    if (Avail.Call(c.pInfo) == 1)
                        ++iTalksAvail;
                }
            if (iTalks > 0)
            {
                strTag = "[talk]  ";
                ++iTalk;
                iLen = SafeAppend(szLine, sizeof(szLine), iLen, " no NPC to turn in to; talks %d (available %d)", iTalks,
                                  iTalksAvail);
                iSigLen = SafeAppend(szSig, sizeof(szSig), iSigLen, "|talk %d %d", iTalks, iTalksAvail);
            }
            else
            {
                strTag = "[none]  ";
                ++iNone;
                iLen = SafeAppend(szLine, sizeof(szLine), iLen, " no NPC to turn in to");
                iSigLen = SafeAppend(szSig, sizeof(szSig), iSigLen, "|none");
            }
        }

        // the detail line is logged only when its signature (no positions) changed, plus a full dump every 20th
        // snapshot (~5 min)
        std::string &strLastSig = g_mapLastSignature[strKey];
        GEBool bChanged = strLastSig != szSig;
        if (bChanged || g_uSnapshot % 20 == 1)
            Log("  %s%s", strTag, szLine);
        if (bChanged)
            strLastSig = szSig;
    }

    // givers: log the changes
    if (mapGivers != g_mapLastGivers)
    {
        GEInt iNew = 0;
        for (auto const &kv : mapGivers)
            if (g_mapLastGivers.find(kv.first) == g_mapLastGivers.end() && ++iNew <= 300)
                Log("  [take] %s", kv.second.c_str());
        GEInt iGone = 0;
        for (auto const &kv : g_mapLastGivers)
            if (mapGivers.find(kv.first) == mapGivers.end() && ++iGone <= 100)
                Log("  [take-gone] %s", kv.second.c_str());
        g_mapLastGivers.swap(mapGivers);
    }

    ::QueryPerformanceCounter(&tEnd);
    Log("snapshot #%u: quests %d (Open %d, Running %d, Success %d, Failed %d, Obsolete %d, Cancelled %d, Lost %d, Won %d)",
        g_uSnapshot, iQuestCount, arrStatus[0], arrStatus[1], arrStatus[2], arrStatus[3], arrStatus[4], arrStatus[5],
        arrStatus[6], arrStatus[7]);
    Log("  infos %d (with quest %d), turn-in index %u quests, giver index %u quests, talk index %u quests", iInfoCount,
        iQuestInfos, static_cast<GEU32>(mapTurnIn.size()), static_cast<GEU32>(mapGive.size()),
        static_cast<GEU32>(mapTalk.size()));
    Log("  READY %d, wait %d, talk-only %d, no-NPC %d; Success-but-no-available-info %d; can take %d", iGreen, iYellow,
        iTalk, iNone, iSuccessNoAvail, iGiverAvail);
    Log("  owners found %d, not found %d, farther than 300 m %d (of them available %d); player %s (%.0f,%.0f,%.0f)",
        iFound, iNotFound, iFar, iFarAvail, bPlayer ? "ok" : "MISSING", fPX, fPY, fPZ);
    Log("  time: index %.2f ms, total %.2f ms; IsAvailable %d calls, sum %.2f ms, max %.3f ms; GetEntity %d calls; "
        "exceptions so far %u",
        Ms(tStart, tIndex), Ms(tStart, tEnd), Avail.iCalls, Avail.dSum, Avail.dMax, iEntityCalls, g_Breaker.Total());
}

// --- driver --------------------------------------------------------------------------------------------------------

void Tick()
{
    if (g_Breaker.AllOff())
        return;

    gCQuestManager_PS *pQM = nullptr;
    gCInfoManager_PS *pIM = nullptr;
    GEInt iQuests = 0, iInfos = 0;
    GEBool bWorld = SafeWorld(&pQM, &pIM, &iQuests, &iInfos);

    // every frame: was a dialog running? (a change made in the last frames of a dialog shows up at the next tick)
    if (bWorld)
        g_Dialog.OnFrame(SafeDialogRunning(pIM) != GEFalse);

    static DWORD s_dwLastWatch = 0;
    DWORD dwNow = ::GetTickCount();
    if (dwNow - s_dwLastWatch < 1000)
        return;
    s_dwLastWatch = dwNow;

    // the gap check needs ticks while there is no world too, so OnTick runs before the world test
    EReadyEvent eReady = g_Ready.OnTick(dwNow, bWorld != GEFalse);
    if (eReady == EReady_No)
        return;
    if (eReady == EReady_Appeared)
    {
        ResetState();
        Log("%s: %d quests, %d infos - state reset, new baseline",
            g_Ready.LastResetWasGap() ? "game thread paused (save loaded?)" : "world ready", iQuests, iInfos);
    }

    GEBool bDialogNow = SafeDialogRunning(pIM);
    WatchStatuses(pQM, g_Dialog.Take(bDialogNow != GEFalse));

    // first snapshot 10 s after the world is ready, then every 15 s; never during a dialog
    if (g_Ready.MsSinceReady(dwNow) < 10000 || (g_bSnapSinceReady && dwNow - g_dwLastSnap < 15000) || bDialogNow)
        return;
    g_bSnapSinceReady = GETrue;
    g_dwLastSnap = dwNow;
    Snapshot(pQM, pIM);
}

void TickGuarded()
{
    __try
    {
        Tick();
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        NoteException("Tick", EExc_Other);
    }
}

mCFunctionHook Hook_Process;
void GE_STDCALL Process(gCSession *a_pThis)
{
    Hook_Process.GetOriginalFunction(&Process)(a_pThis);
    TickGuarded();
}

void Install()
{
    GELPVoid pTarget = ::GetModuleHandleA("Game.dll") ? PROC_Game("?Process@gCSession@@UAEXXZ") : nullptr;
    if (!pTarget || !Hook_Process.Prepare(pTarget, &Process).ThisCall().Hook())
    {
        Log("install: hook gCSession::Process FAILED - diagnostics disabled");
        return;
    }
    Log("install: ok - first snapshot 10 s after a save is loaded, then every 15 s (not during dialogs)");
}

} // namespace

extern "C" __declspec(dllexport) gSScriptInit const *GE_STDCALL ScriptInit(void)
{
    ::MoveFileExA("QuestMarkersDiag.log", "QuestMarkersDiag.prev.log", MOVEFILE_REPLACE_EXISTING);
    g_pLog = std::fopen("QuestMarkersDiag.log", "w");
    Log("Script_QuestMarkersDiag " QMD_VERSION " (read-only diagnostics)");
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
