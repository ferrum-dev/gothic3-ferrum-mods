// QuestMarkersDiagLogic.h - the parts of Script_QuestMarkersDiag.dll that do not touch the engine.
// Standard C++ only (no SDK, no windows.h), so tests\QuestMarkersDiagLogicTest.cpp can run them outside the game.
//
// Since 1.1.0:
//   - SafeAppend:     snprintf into a fixed buffer that never writes past it (1.0.0 could, on a truncated line).
//   - CReadyGate:     the world appeared / disappeared / the game thread stood still (save loading) -> reset state.
//   - CDialogClock:   dialog state sampled every frame, so a change right after a dialog is not called "OUTSIDE".
//   - CStatusTracker: last status per quest, cleared on reset (1.0.0 compared a new save with the old one).
//   - CBreaker:       separate limits for IsAvailable and for everything else; too many -> diagnostics stop.
//   - Classify / SkipTurnIn / SkipGiver: the same candidate rules as QuestMarkers 1.7.
//   - AppendCandidate: the log line (with positions) and the change signature (without them) are built together.

#pragma once

#include <cstdarg>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <string>
#include <unordered_map>

namespace questmarkersdiag
{

// --- text ----------------------------------------------------------------------------------------------------------

// Appends to a_pBuf (size a_uSize), whose current length is a_iLen. Returns the new length, always in
// [0, a_uSize - 1]: a truncated or failed vsnprintf can no longer push the length past the buffer.
inline int SafeAppend(char *a_pBuf, std::size_t a_uSize, int a_iLen, char const *a_strFormat, ...)
{
    if (!a_pBuf || a_uSize == 0)
        return 0;
    int const iMax = static_cast<int>(a_uSize) - 1;
    if (a_iLen < 0)
        a_iLen = 0;
    if (a_iLen >= iMax)
    {
        a_pBuf[iMax] = '\0';
        return iMax;
    }
    va_list args;
    va_start(args, a_strFormat);
    int iWritten = std::vsnprintf(a_pBuf + a_iLen, a_uSize - static_cast<std::size_t>(a_iLen), a_strFormat, args);
    va_end(args);
    if (iWritten < 0)
    {
        a_pBuf[a_iLen] = '\0'; // encoding error: keep what was there
        return a_iLen;
    }
    int iNew = a_iLen + iWritten;
    return iNew > iMax ? iMax : iNew;
}

// --- world ready / save loading ------------------------------------------------------------------------------------

enum EReadyEvent
{
    EReady_No,       // no world (main menu, loading screen)
    EReady_Appeared, // first tick with a world: state was reset, baseline starts now
    EReady_Yes,      // world present, nothing special
};

// Called once per watch tick. Resets (returns EReady_Appeared) when the world appears after being absent, and also
// when the ticks stopped for longer than a_uGapMs: while a save loads, gCSession::Process is not called, and the
// player entity may survive a quick load, so "no player" alone does not catch every load.
class CReadyGate
{
  public:
    explicit CReadyGate(std::uint32_t a_uGapMs = 3000) : m_uGapMs(a_uGapMs) {}

    EReadyEvent OnTick(std::uint32_t a_uNow, bool a_bWorld)
    {
        bool bGap = m_bHaveTick && (a_uNow - m_uLastTick) > m_uGapMs; // unsigned: GetTickCount wrap is fine
        m_bHaveTick = true;
        m_uLastTick = a_uNow;
        if (!a_bWorld)
        {
            m_bReady = false;
            return EReady_No;
        }
        if (!m_bReady || bGap)
        {
            m_bReady = true;
            m_uReadySince = a_uNow;
            m_bGapReset = bGap && m_bWasReadyOnce;
            m_bWasReadyOnce = true;
            return EReady_Appeared;
        }
        return EReady_Yes;
    }

    std::uint32_t MsSinceReady(std::uint32_t a_uNow) const { return m_bReady ? a_uNow - m_uReadySince : 0; }
    bool LastResetWasGap() const { return m_bGapReset; } // for the log: "pause" instead of "world ready"

  private:
    std::uint32_t m_uGapMs;
    std::uint32_t m_uLastTick = 0;
    std::uint32_t m_uReadySince = 0;
    bool m_bHaveTick = false;
    bool m_bReady = false;
    bool m_bWasReadyOnce = false;
    bool m_bGapReset = false;
};

// --- dialog context ------------------------------------------------------------------------------------------------

enum EDialogContext
{
    EDialog_Outside, // no dialog was seen since the previous watch tick
    EDialog_During,  // a dialog is running now
    EDialog_After,   // no dialog now, but one ran after the previous watch tick: the change may come from it
};

inline char const *DialogContextName(EDialogContext a_e)
{
    switch (a_e)
    {
    case EDialog_During:
        return "during dialog";
    case EDialog_After:
        return "right after a dialog";
    default:
        return "OUTSIDE dialog";
    }
}

// OnFrame: every gCSession::Process. Take: once per watch tick, returns the context for the changes found now.
class CDialogClock
{
  public:
    void OnFrame(bool a_bRunning)
    {
        if (a_bRunning)
            m_bSeenSinceTake = true;
    }

    EDialogContext Take(bool a_bRunningNow)
    {
        EDialogContext e = a_bRunningNow ? EDialog_During : (m_bSeenSinceTake ? EDialog_After : EDialog_Outside);
        m_bSeenSinceTake = a_bRunningNow; // a dialog running now still counts for the next tick
        return e;
    }

    void Reset() { m_bSeenSinceTake = false; }

  private:
    bool m_bSeenSinceTake = false;
};

// --- quest status changes ------------------------------------------------------------------------------------------

class CStatusTracker
{
  public:
    // Returns true and the previous status when a_strKey was seen before with another status.
    // The first sighting only records the status (baseline), it is not a change.
    bool Observe(std::string const &a_strKey, int a_iStatus, int *a_pFrom)
    {
        auto it = m_map.find(a_strKey);
        if (it == m_map.end())
        {
            m_map.emplace(a_strKey, a_iStatus);
            return false;
        }
        if (it->second == a_iStatus)
            return false;
        if (a_pFrom)
            *a_pFrom = it->second;
        it->second = a_iStatus;
        return true;
    }

    void Reset() { m_map.clear(); }
    std::size_t Size() const { return m_map.size(); }

  private:
    std::unordered_map<std::string, int> m_map;
};

// --- circuit breaker -----------------------------------------------------------------------------------------------

enum EExceptionKind
{
    EExc_IsAvailable,
    EExc_Other,
};

class CBreaker
{
  public:
    CBreaker(unsigned a_uMaxAvail = 20, unsigned a_uMaxTotal = 50, unsigned a_uLogFirst = 10)
        : m_uMaxAvail(a_uMaxAvail), m_uMaxTotal(a_uMaxTotal), m_uLogFirst(a_uLogFirst)
    {
    }

    // Returns true when this exception should be written to the log (the first a_uLogFirst of them).
    bool Note(EExceptionKind a_eKind)
    {
        ++m_uTotal;
        if (a_eKind == EExc_IsAvailable && ++m_uAvail >= m_uMaxAvail)
            m_bAvailOff = true;
        if (m_uTotal >= m_uMaxTotal)
            m_bAllOff = true;
        return m_uTotal <= m_uLogFirst;
    }

    bool AvailOff() const { return m_bAvailOff || m_bAllOff; }
    bool AllOff() const { return m_bAllOff; }
    unsigned Total() const { return m_uTotal; }
    unsigned Avail() const { return m_uAvail; }

  private:
    unsigned m_uMaxAvail, m_uMaxTotal, m_uLogFirst;
    unsigned m_uTotal = 0, m_uAvail = 0;
    bool m_bAvailOff = false, m_bAllOff = false;
};

// --- candidate rules (same numbers as gEInfoCondType / gEQuestStatus in the SDK) ------------------------------------

enum ECond
{
    ECond_Open = 5,
    ECond_Activator = 6,
    ECond_Running = 7,
    ECond_Delivery = 8,
    ECond_PartDelivery = 9,
    ECond_Success = 10,
    ECond_Ready = 19,
};

enum EStatus
{
    EStatus_Open = 0,
    EStatus_Running = 1,
    EStatus_Success = 2,
};

enum ERole
{
    ERole_None,
    ERole_TurnIn, // Success / Delivery / PartDelivery
    ERole_Give,   // Open / Activator / Ready
    ERole_Talk,   // Running: hints and next steps of a running quest (shown by QuestMarkers 1.7)
};

inline ERole Classify(int a_iCond)
{
    switch (a_iCond)
    {
    case ECond_Success:
    case ECond_Delivery:
    case ECond_PartDelivery:
        return ERole_TurnIn;
    case ECond_Open:
    case ECond_Activator:
    case ECond_Ready:
        return ERole_Give;
    case ECond_Running:
        return ERole_Talk;
    default:
        return ERole_None;
    }
}

// QuestMarkers 1.7 (Script_QuestMarkers.cpp, turn-in loop): a permanent info only counts for PartDelivery (you can
// bring more), a normal one only while not given; a quest in Success only turns in through a Success info.
inline bool SkipTurnIn(int a_iCond, bool a_bGiven, bool a_bPermanent, int a_iQuestStatus)
{
    if (a_bPermanent ? a_iCond != ECond_PartDelivery : a_bGiven)
        return true;
    if (a_iQuestStatus == EStatus_Success && a_iCond != ECond_Success)
        return true;
    return false;
}

// Givers and talks: an info that was already told and is not permanent is gone.
inline bool SkipGiver(bool a_bGiven, bool a_bPermanent) { return a_bGiven && !a_bPermanent; }

inline bool IsWorldOwner(std::string const &a_strOwnerLower)
{
    return a_strOwnerLower.empty() || a_strOwnerLower == "world_mcp" || a_strOwnerLower == "pc_hero";
}

// --- one turn-in candidate in the snapshot line --------------------------------------------------------------------

struct SCandidateView
{
    char const *strOwner;
    char const *strCond;
    int iAvail;     // 1 / 0 / -1 (exception or switched off)
    bool bCallOk;   // GetEntity did not throw
    bool bFound;    // owner entity found
    float fX, fY, fZ, fDistM;
    bool bEnabled, bRange, bCached, bDead;
};

// Appends one candidate to the log line (with position and distance) and to the signature (without them: they change
// whenever NPCs walk, and the line is logged only when the signature changes). Both lengths stay inside their buffers.
inline void AppendCandidate(char *a_pLine, std::size_t a_uLineSize, int *a_pLineLen, char *a_pSig,
                            std::size_t a_uSigSize, int *a_pSigLen, SCandidateView const &c)
{
    char const *strOwner = c.strOwner ? c.strOwner : "";
    char const *strCond = c.strCond ? c.strCond : "?";
    if (c.bFound)
    {
        *a_pLineLen = SafeAppend(a_pLine, a_uLineSize, *a_pLineLen,
                                 " | %s %s avail=%d pos=(%.0f,%.0f,%.0f) %.0fm en=%d rng=%d cache=%d dead=%d", strOwner,
                                 strCond, c.iAvail, c.fX, c.fY, c.fZ, c.fDistM, c.bEnabled, c.bRange, c.bCached, c.bDead);
        *a_pSigLen = SafeAppend(a_pSig, a_uSigSize, *a_pSigLen, "|%s %s %d en=%d rng=%d cache=%d dead=%d", strOwner,
                                strCond, c.iAvail, c.bEnabled, c.bRange, c.bCached, c.bDead);
    }
    else
    {
        char const *strWhy = c.bCallOk ? "" : " (exception)";
        *a_pLineLen = SafeAppend(a_pLine, a_uLineSize, *a_pLineLen, " | %s %s avail=%d NOT FOUND%s", strOwner, strCond,
                                 c.iAvail, strWhy);
        *a_pSigLen = SafeAppend(a_pSig, a_uSigSize, *a_pSigLen, "|%s %s %d nf%s", strOwner, strCond, c.iAvail, strWhy);
    }
}

} // namespace questmarkersdiag
