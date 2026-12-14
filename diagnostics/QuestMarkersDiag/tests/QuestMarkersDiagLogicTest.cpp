// Offline unit test for QuestMarkersDiagLogic.h (the engine-free part of Script_QuestMarkersDiag.dll).
// Test data: quest names, owners and coordinates from runs\run1-20261210.log.
// Exit code = number of failed checks. Run: build\tests\Release\QuestMarkersDiag_LogicTest.exe or ctest -C Release.

#include "QuestMarkersDiagLogic.h"

#include <cstdio>
#include <cstring>
#include <string>

using namespace questmarkersdiag;

static int const kObsolete = 4; // gEQuestStatus_Obsolete

static int g_iFails = 0;
static int g_iChecks = 0;

static void Check(bool a_bOk, char const *a_strWhat)
{
    ++g_iChecks;
    if (!a_bOk)
        ++g_iFails;
    std::printf("[%s] %s\n", a_bOk ? "PASS" : "FAIL", a_strWhat);
}

// --- SafeAppend ----------------------------------------------------------------------------------------------------

// buffer of 16 bytes followed by a guard area that must stay untouched
struct SGuarded
{
    char buf[16];
    char guard[64];
    SGuarded()
    {
        std::memset(buf, 'x', sizeof(buf));
        std::memset(guard, 0x5A, sizeof(guard));
    }
    bool GuardOk() const
    {
        for (char c : guard)
            if (c != 0x5A)
                return false;
        return true;
    }
};

static void TestSafeAppend()
{
    {
        SGuarded g;
        int n = SafeAppend(g.buf, sizeof(g.buf), 0, "%s", "abc");
        n = SafeAppend(g.buf, sizeof(g.buf), n, "%d", 42);
        Check(n == 5 && std::strcmp(g.buf, "abc42") == 0 && g.GuardOk(), "append: normal text, length = written");
    }
    {
        SGuarded g;
        int n = SafeAppend(g.buf, sizeof(g.buf), 0, "%s", "0123456789abcdefXYZ-way-too-long");
        Check(n == 15 && g.buf[15] == '\0' && std::strncmp(g.buf, "0123456789abcde", 15) == 0 && g.GuardOk(),
              "append: truncated -> length clamped to size-1, terminated, guard intact");
        // 1.0.0 bug: the next append used the unclamped length (would be 32) and wrote past the buffer
        int n2 = SafeAppend(g.buf, sizeof(g.buf), n, " no NPC to turn in to");
        Check(n2 == 15 && g.GuardOk(), "append after truncation: no write, guard intact (the 1.0.0 overflow)");
    }
    {
        SGuarded g;
        int n = SafeAppend(g.buf, sizeof(g.buf), 1000, "%s", "zzz");
        Check(n == 15 && g.buf[15] == '\0' && g.GuardOk(), "append: length already past the buffer -> clamped");
    }
    {
        SGuarded g;
        int n = SafeAppend(g.buf, sizeof(g.buf), -1, "%s", "ok");
        Check(n == 2 && std::strcmp(g.buf, "ok") == 0 && g.GuardOk(), "append: negative length (snprintf error) -> 0");
    }
    {
        SGuarded g;
        int n = SafeAppend(g.buf, sizeof(g.buf), 0, "%s", "0123456789abcde"); // exactly 15 chars
        Check(n == 15 && std::strcmp(g.buf, "0123456789abcde") == 0 && g.GuardOk(), "append: exact fit");
    }
    {
        char one[1] = {'q'};
        int n = SafeAppend(one, 1, 0, "%s", "abc");
        Check(n == 0 && one[0] == '\0', "append: 1-byte buffer holds only the terminator");
        Check(SafeAppend(nullptr, 10, 3, "x") == 0, "append: null buffer -> 0, no crash");
    }
    {
        // the real snapshot line: many candidates, never past 2048
        char line[2048];
        int n = SafeAppend(line, sizeof(line), 0, "Bakaresh_Deal [Running, Report, 200 XP, Varant/Bakaresh/]:");
        for (int i = 0; i < 200; ++i)
            n = SafeAppend(line, sizeof(line), n, " | Sigmor Delivery avail=1 pos=(39361,3387,-101168) 172m en=1");
        Check(n == 2047 && line[2047] == '\0' && std::strlen(line) == 2047, "append: 200 candidates stop at 2047");
    }
}

// --- CReadyGate ----------------------------------------------------------------------------------------------------

static void TestReadyGate()
{
    CReadyGate g(3000);
    Check(g.OnTick(1000, false) == EReady_No, "ready: main menu -> No");
    Check(g.OnTick(2000, true) == EReady_Appeared && !g.LastResetWasGap(), "ready: world appears -> Appeared");
    Check(g.OnTick(3000, true) == EReady_Yes, "ready: next second -> Yes");
    Check(g.MsSinceReady(12000) == 10000, "ready: MsSinceReady counts from the Appeared tick");

    // load from the menu: the player disappears for a few ticks
    Check(g.OnTick(4000, false) == EReady_No && g.MsSinceReady(4000) == 0, "ready: player gone -> No, timer 0");
    Check(g.OnTick(5000, true) == EReady_Appeared, "ready: back -> Appeared again (state reset)");

    // quick load: the player never disappears, but Process is not called while loading
    Check(g.OnTick(6000, true) == EReady_Yes, "ready: normal tick");
    Check(g.OnTick(6000 + 3001, true) == EReady_Appeared && g.LastResetWasGap(),
          "ready: 3 s without ticks (quick load) -> Appeared, marked as gap");
    Check(g.OnTick(6000 + 3001 + 2999, true) == EReady_Yes, "ready: 2.999 s gap is not a load");

    // GetTickCount wraps after 49.7 days
    CReadyGate w(3000);
    Check(w.OnTick(0xFFFFFF00u, true) == EReady_Appeared, "ready wrap: appears just before the wrap");
    Check(w.OnTick(0x00000300u, true) == EReady_Yes, "ready wrap: 1 s later across 0 -> no false gap");
    Check(w.MsSinceReady(0x00000300u) == 0x400u, "ready wrap: MsSinceReady across 0");
}

// --- CDialogClock --------------------------------------------------------------------------------------------------

static void TestDialogClock()
{
    CDialogClock d;
    d.OnFrame(false);
    Check(d.Take(false) == EDialog_Outside, "dialog: no dialog at all -> OUTSIDE");

    d.OnFrame(true);
    Check(d.Take(true) == EDialog_During, "dialog: running at the tick -> during");

    // 1.0.0 false "OUTSIDE": the dialog ends between two ticks, the change shows up at the next tick
    d.OnFrame(true);
    d.OnFrame(true);
    d.OnFrame(false);
    d.OnFrame(false);
    Check(d.Take(false) == EDialog_After, "dialog: ended since the last tick -> right after a dialog");
    d.OnFrame(false);
    Check(d.Take(false) == EDialog_Outside, "dialog: one more quiet second -> OUTSIDE again");

    // a dialog of one frame only, between ticks
    d.OnFrame(false);
    d.OnFrame(true);
    d.OnFrame(false);
    Check(d.Take(false) == EDialog_After, "dialog: a single dialog frame is not lost");

    // running at the tick, then ends before any frame of the next second
    d.OnFrame(true);
    d.Take(true);
    Check(d.Take(false) == EDialog_After, "dialog: running at the previous tick counts for the next one");

    d.OnFrame(true);
    d.Reset();
    Check(d.Take(false) == EDialog_Outside, "dialog: Reset forgets the dialog of the old save");

    Check(std::strcmp(DialogContextName(EDialog_Outside), "OUTSIDE dialog") == 0 &&
              std::strcmp(DialogContextName(EDialog_During), "during dialog") == 0 &&
              std::strcmp(DialogContextName(EDialog_After), "right after a dialog") == 0,
          "dialog: log names");
}

// --- CStatusTracker ------------------------------------------------------------------------------------------------

static void TestStatusTracker()
{
    CStatusTracker t;
    int iFrom = -7;
    Check(!t.Observe("bakaresh_nomads", EStatus_Open, &iFrom) && iFrom == -7, "status: first sighting is a baseline");
    Check(!t.Observe("bakaresh_nomads", EStatus_Open, &iFrom), "status: same status -> no change");
    Check(t.Observe("bakaresh_nomads", EStatus_Success, &iFrom) && iFrom == EStatus_Open,
          "status: Open -> Success reported with the old status");
    Check(!t.Observe("bakaresh_nomads", EStatus_Success, &iFrom), "status: reported once");
    Check(t.Observe("bakaresh_nomads", EStatus_Open, nullptr), "status: null out pointer is fine");

    // the 1.0.0 bug, replayed: save A, then save B is loaded
    CStatusTracker s;
    char const *quests[] = {"rasaruskillakrabor", "bakaresh_nomads", "rasarusbringslaves", "raiderslivebakaresh"};
    for (char const *q : quests)
        s.Observe(q, EStatus_Open, nullptr); // save A: all Open
    s.Reset();                               // the world disappeared / the thread paused -> ResetState
    int iChanges = 0;
    for (char const *q : quests)
        iChanges += s.Observe(q, kObsolete, nullptr) ? 1 : 0; // save B: other statuses
    Check(iChanges == 0 && s.Size() == 4, "status: after Reset a loaded save is a new baseline, not 4 false changes");

    // without the reset (what 1.0.0 did) the same data gives 4 changes - the test data really differ
    CStatusTracker n;
    for (char const *q : quests)
        n.Observe(q, EStatus_Open, nullptr);
    iChanges = 0;
    for (char const *q : quests)
        iChanges += n.Observe(q, kObsolete, nullptr) ? 1 : 0;
    Check(iChanges == 4, "status: control - without Reset the same load gives 4 changes");
}

// --- CBreaker ------------------------------------------------------------------------------------------------------

static void TestBreaker()
{
    CBreaker b(3, 5, 2);
    Check(b.Note(EExc_Other) && b.Note(EExc_Other) && !b.Note(EExc_Other), "breaker: only the first 2 are logged");
    Check(!b.AvailOff() && !b.AllOff(), "breaker: 3 other exceptions do not switch IsAvailable off (1.0.0 did)");
    b.Note(EExc_IsAvailable);
    Check(!b.AvailOff() && !b.AllOff() && b.Avail() == 1 && b.Total() == 4, "breaker: counters");
    b.Note(EExc_IsAvailable);
    Check(b.AllOff() && b.AvailOff() && b.Total() == 5, "breaker: total limit -> everything off");

    CBreaker a(3, 50, 10);
    a.Note(EExc_IsAvailable);
    a.Note(EExc_IsAvailable);
    Check(!a.AvailOff(), "breaker: 2 of 3 in IsAvailable -> still on");
    a.Note(EExc_IsAvailable);
    Check(a.AvailOff() && !a.AllOff(), "breaker: 3 in IsAvailable -> IsAvailable off, the rest keeps running");

    CBreaker d; // defaults used by the DLL
    for (int i = 0; i < 49; ++i)
        d.Note(EExc_Other);
    Check(!d.AllOff() && !d.AvailOff(), "breaker defaults: 49 other -> still running");
    d.Note(EExc_Other);
    Check(d.AllOff(), "breaker defaults: 50 -> stopped");
}

// --- candidate rules (QuestMarkers 1.7) ----------------------------------------------------------------------------

static void TestRules()
{
    Check(Classify(ECond_Success) == ERole_TurnIn && Classify(ECond_Delivery) == ERole_TurnIn &&
              Classify(ECond_PartDelivery) == ERole_TurnIn,
          "classify: Success / Delivery / PartDelivery -> turn-in");
    Check(Classify(ECond_Open) == ERole_Give && Classify(ECond_Activator) == ERole_Give &&
              Classify(ECond_Ready) == ERole_Give,
          "classify: Open / Activator / Ready -> giver");
    Check(Classify(ECond_Running) == ERole_Talk, "classify: Running -> talk (1.0.0 ignored these)");
    Check(Classify(0) == ERole_None && Classify(3) == ERole_None && Classify(51) == ERole_None && Classify(-1) == ERole_None,
          "classify: Crime / General / End / garbage -> none");

    // SkipTurnIn(cond, given, permanent, quest status)
    Check(!SkipTurnIn(ECond_Delivery, false, false, EStatus_Running), "turn-in: Delivery, not given, Running -> kept");
    Check(SkipTurnIn(ECond_Delivery, true, false, EStatus_Running), "turn-in: already given -> skipped");
    Check(!SkipTurnIn(ECond_PartDelivery, true, true, EStatus_Running),
          "turn-in: permanent PartDelivery (bring more) -> kept even when given");
    Check(SkipTurnIn(ECond_Delivery, false, true, EStatus_Running),
          "turn-in: permanent Delivery -> skipped (1.0.0 kept it)");
    Check(SkipTurnIn(ECond_Success, false, true, EStatus_Success), "turn-in: permanent Success -> skipped");
    Check(!SkipTurnIn(ECond_Success, false, false, EStatus_Success), "turn-in: quest Success + Success info -> kept");
    Check(SkipTurnIn(ECond_Delivery, false, false, EStatus_Success),
          "turn-in: quest Success + Delivery info -> skipped (only Success turns in)");

    Check(!SkipGiver(false, false) && !SkipGiver(false, true) && !SkipGiver(true, true) && SkipGiver(true, false),
          "giver: only 'told and not permanent' is skipped (1.0.0 did not filter givers)");

    Check(IsWorldOwner("") && IsWorldOwner("world_mcp") && IsWorldOwner("pc_hero") && !IsWorldOwner("silvio") &&
              !IsWorldOwner("World_MCP"),
          "owner: world / hero owners (lower case input)");
}

// --- AppendCandidate: log line and signature -----------------------------------------------------------------------

static void Sig(SCandidateView const &v, std::string *a_pLine, std::string *a_pSig)
{
    char line[512], sig[512];
    int l = SafeAppend(line, sizeof(line), 0, "Bakaresh_Crawler:");
    int s = SafeAppend(sig, sizeof(sig), 0, "Bakaresh_Crawler:");
    AppendCandidate(line, sizeof(line), &l, sig, sizeof(sig), &s, v);
    *a_pLine = line;
    *a_pSig = sig;
}

static void TestCandidate()
{
    SCandidateView silvio = {"Silvio", "Success", 0,      true,  true,  42112.f, 748.f, -102481.f,
                             187.f,    true,      false,  false, false};
    std::string line1, sig1, line2, sig2;
    Sig(silvio, &line1, &sig1);
    Check(line1 == "Bakaresh_Crawler: | Silvio Success avail=0 pos=(42112,748,-102481) 187m en=1 rng=0 cache=0 dead=0",
          "candidate: log line format is the same as in 1.0.0 logs");
    Check(sig1.find("42112") == std::string::npos && sig1.find("187") == std::string::npos,
          "candidate: signature has no position / distance");

    SCandidateView walked = silvio;
    walked.fX = 50000.f;
    walked.fDistM = 9.f;
    Sig(walked, &line2, &sig2);
    Check(line1 != line2 && sig1 == sig2, "candidate: NPC walked -> line differs, signature same (not re-logged)");

    SCandidateView ready = silvio;
    ready.iAvail = 1;
    Sig(ready, &line2, &sig2);
    Check(sig1 != sig2, "candidate: avail 0 -> 1 changes the signature");

    SCandidateView dead = silvio;
    dead.bDead = true;
    Sig(dead, &line2, &sig2);
    Check(sig1 != sig2, "candidate: dead changes the signature");

    SCandidateView nf = {"Akrabor", "Success", -1, true, false, 0, 0, 0, -1, false, false, false, false};
    SCandidateView ex = nf;
    ex.bCallOk = false;
    std::string lnf, snf, lex, sex;
    Sig(nf, &lnf, &snf);
    Sig(ex, &lex, &sex);
    Check(lnf == "Bakaresh_Crawler: | Akrabor Success avail=-1 NOT FOUND" &&
              lex == "Bakaresh_Crawler: | Akrabor Success avail=-1 NOT FOUND (exception)",
          "candidate: NOT FOUND / exception lines");
    Check(snf != sex && snf != sig1, "candidate: found / not found / exception have different signatures");

    // 1.0.0 stripped positions from the text: an owner named like "pos=(" or a distance-like token broke it
    SCandidateView odd = silvio;
    odd.strOwner = "pos=(odd";
    std::string lodd, sodd, lodd2, sodd2;
    Sig(odd, &lodd, &sodd);
    odd.iAvail = 1;
    Sig(odd, &lodd2, &sodd2);
    Check(sodd != sodd2, "candidate: odd owner name does not hide an avail change");

    SCandidateView nul = {nullptr, nullptr, 0, true, false, 0, 0, 0, -1, false, false, false, false};
    std::string ln, sn;
    Sig(nul, &ln, &sn);
    Check(ln == "Bakaresh_Crawler: |  ? avail=0 NOT FOUND", "candidate: null names do not crash");

    // many candidates into small buffers: both stay inside
    char line[64], sig[32];
    int l = 0, s = 0;
    for (int i = 0; i < 50; ++i)
        AppendCandidate(line, sizeof(line), &l, sig, sizeof(sig), &s, silvio);
    Check(l == 63 && s == 31 && line[63] == '\0' && sig[31] == '\0', "candidate: small buffers are filled, not overrun");
}

int main()
{
    TestSafeAppend();
    TestReadyGate();
    TestDialogClock();
    TestStatusTracker();
    TestBreaker();
    TestRules();
    TestCandidate();
    std::printf("\n%d checks, %d FAIL\n", g_iChecks, g_iFails);
    return g_iFails;
}
