// Offline test for AutoStealLogic.h. Argument (optional): the game folder - then the pattern search also runs on the
// installed Script_QuickLoot.dll and Script_TimeMultiplier.dll files. Exit code = number of failed checks.
// Run: ctest -C Release in mod\build.

#include "AutoStealLogic.h"

#include <cstdio>
#include <string>
#include <vector>

using namespace autosteal;

static int g_iFails = 0, g_iChecks = 0;

static void Check(bool a_bOk, char const *a_strWhat)
{
    ++g_iChecks;
    if (!a_bOk)
        ++g_iFails;
    std::printf("[%s] %s\n", a_bOk ? "PASS" : "FAIL", a_strWhat);
}

// A fake module: headers, one executable section at 0x1000, data at 0x3000.
uint32_t const BASE = 0x20000000, MODULE_SIZE = 0x4000, CODE = 0x1000, DATA = 0x3000;
uint32_t const TOGGLE = BASE + DATA, STEAL = BASE + DATA + 1, COMBAT = BASE + DATA + 2, TM_ON = BASE + DATA + 3;
uint32_t const PERK = BASE + DATA + 0x10;

struct Fake
{
    std::vector<uint8_t> b = std::vector<uint8_t>(MODULE_SIZE, 0);

    Fake()
    {
        auto *pDos = reinterpret_cast<IMAGE_DOS_HEADER *>(b.data());
        pDos->e_lfanew = 0x80;
        auto *pNt = reinterpret_cast<IMAGE_NT_HEADERS32 *>(b.data() + 0x80);
        pNt->FileHeader.NumberOfSections = 1;
        pNt->FileHeader.SizeOfOptionalHeader = sizeof(IMAGE_OPTIONAL_HEADER32);
        IMAGE_SECTION_HEADER *pSection = IMAGE_FIRST_SECTION(pNt);
        pSection->VirtualAddress = CODE;
        pSection->Misc.VirtualSize = 0x1000;
        pSection->Characteristics = IMAGE_SCN_MEM_EXECUTE | IMAGE_SCN_MEM_READ;
        std::memcpy(&b[DATA + 0x10], "Perk_MasterThief", 17);
    }

    void Put(uint32_t a_uAt, std::initializer_list<uint8_t> a_Bytes)
    {
        for (uint8_t u : a_Bytes)
            b[a_uAt++] = u;
    }

    void Put32(uint32_t a_uAt, uint32_t a_u)
    {
        std::memcpy(&b[a_uAt], &a_u, 4);
    }

    void Toggle(uint32_t at)
    {
        Put(at, {0x80, 0x3D, 0, 0, 0, 0, 0x00, 0xC6, 0x05, 0, 0, 0, 0, 0x01, 0x0F, 0x94, 0x05});
        Put32(at + 2, TOGGLE);
        Put32(at + 17, TOGGLE);
    }

    void Steal(uint32_t at)
    {
        Put(at, {0x80, 0x3D, 0, 0, 0, 0, 0x00, 0x74, 0x10, 0x68});
        Put32(at + 2, STEAL);
        Put32(at + 10, PERK);
        Put(at + 0x20, {0x83, 0xF8, 0x03, 0x75, 0x05, 0x80, 0x3D, 0, 0, 0, 0, 0x00});
        Put32(at + 0x27, COMBAT);
    }

    void AutoLoot(uint32_t at)
    {
        Put(at, {0x55, 0x8B, 0xEC, 0x81, 0xEC, 0x40, 0, 0, 0, 0x80, 0x3D, 0, 0, 0, 0, 0x00, 0x53, 0x56, 0x57});
        Put32(at + 11, COMBAT);
    }

    void TimeMultiplier(uint32_t at)
    {
        Put(at, {0x55, 0x8B, 0xEC, 0x83, 0xE4, 0xF8});
        Put(at + 0x40, {0xA0, 0, 0, 0, 0, 0x84, 0xC0, 0x74, 0x07, 0x32, 0xC0, 0xA2});
        Put32(at + 0x41, TM_ON);
        Put32(at + 0x4C, TM_ON);
    }

    Image Img() const
    {
        Image i;
        i.pData = b.data();
        i.uSize = MODULE_SIZE;
        i.uBase = BASE;
        return i;
    }
};

static void TestPatterns()
{
    Fake f;
    Check(FindToggle(f.Img()).iMatches == 0 && FindStealFlags(f.Img()).iMatches == 0 &&
              FindAutoLoot(f.Img(), COMBAT).iMatches == 0 && !FindTimeMultiplierUpdate(f.Img()).uUpdate,
          "patterns: nothing found in empty code");

    f.Toggle(CODE + 0x100);
    f.Steal(CODE + 0x200);
    f.AutoLoot(CODE + 0x400);
    f.TimeMultiplier(CODE + 0x600);
    Match t = FindToggle(f.Img());
    Check(t.iMatches == 1 && t.uAddress == TOGGLE, "toggle: found");
    StealFlags s = FindStealFlags(f.Img());
    Check(s.iMatches == 1 && s.uSteal == STEAL && s.uCombat == COMBAT, "steal check: both flags found");
    Match a = FindAutoLoot(f.Img(), COMBAT);
    Check(a.iMatches == 1 && a.uAddress == BASE + CODE + 0x400, "autoloot: function found");
    Check(FindAutoLoot(f.Img(), STEAL).iMatches == 0, "autoloot: another flag in the prologue does not match");
    Update u = FindTimeMultiplierUpdate(f.Img());
    Check(u.iMatches == 1 && u.uUpdate == BASE + CODE + 0x600 && u.uFlag == TM_ON,
          "timemultiplier: update function and flag found");

    Fake Twice = f;
    Twice.Toggle(CODE + 0x800);
    Twice.Steal(CODE + 0x900);
    Twice.AutoLoot(CODE + 0xA00);
    Twice.TimeMultiplier(CODE + 0xB00);
    Check(FindToggle(Twice.Img()).iMatches == 2 && FindStealFlags(Twice.Img()).iMatches == 2 &&
              FindAutoLoot(Twice.Img(), COMBAT).iMatches == 2 && !FindTimeMultiplierUpdate(Twice.Img()).uUpdate,
          "patterns: two matches are reported, not guessed");

    Fake Other = f;
    Other.b[DATA + 0x10] = 'X';
    Check(FindStealFlags(Other.Img()).iMatches == 0, "steal check: needs the Perk_MasterThief string");

    Fake Outside = f;
    Outside.Put32(CODE + 0x102, 0x10);
    Outside.Put32(CODE + 0x111, 0x10);
    Check(FindToggle(Outside.Img()).iMatches == 0, "toggle: a flag outside the module does not count");

    Fake NoStart = f;
    NoStart.b[CODE + 0x600] = 0x00;
    Check(!FindTimeMultiplierUpdate(NoStart.Img()).uUpdate, "timemultiplier: no prologue -> not hooked");
}

static void TestDecisions()
{
    Check(IsTrue("TRUE") && IsTrue("1") && !IsTrue("yes") && !IsTrue("false"), "ini bool");
    Check(IsSleepTask("ZS_Sleep") && IsSleepTask("zs_magicsleep"), "sleeping: both tasks, any case");
    Check(!IsSleepTask("ZS_SitDown") && !IsSleepTask("") && !IsSleepTask(nullptr), "sleeping: nothing else");
    Check(CanRob(true, false, true, true), "rob: all conditions hold");
    Check(!CanRob(false, false, true, true) && !CanRob(true, true, true, true) && !CanRob(true, false, false, true) &&
              !CanRob(true, false, true, false),
          "rob: each condition alone blocks");

    // F11 (Debug=true): only for the game's own window
    Check(HotkeyForUs(true, 1234, 1234), "F11: game window in front -> reacts");
    Check(!HotkeyForUs(true, 999, 1234), "F11: another program in front -> ignored");
    Check(!HotkeyForUs(true, 0, 1234) && !HotkeyForUs(true, 0, 0), "F11: no foreground window -> ignored");
    Check(!HotkeyForUs(false, 1234, 1234), "F11: key not down -> nothing");
    HWND hOwn = ::CreateWindowExA(0, "STATIC", "AutoStealTest", 0, 0, 0, 1, 1, HWND_MESSAGE, nullptr, nullptr, nullptr);
    Check(hOwn && WindowProcessId(hOwn) == ::GetCurrentProcessId(), "window pid: own window -> own process");
    if (hOwn)
        ::DestroyWindow(hOwn);
    Check(WindowProcessId(::GetShellWindow()) != ::GetCurrentProcessId(), "window pid: shell window -> other process");
    Check(WindowProcessId(nullptr) == 0, "window pid: no window -> 0");
}

static void TestRestore()
{
    GameState None, Info, Menu, Page;
    Info.bInfo = true;
    Menu.bMenu = true;
    Page.bPage = true;
    auto const Give = [](GameState s) { return [s] { return s; }; };

    bool p = false;
    Check(DecideRestore(p, true, false, 10000, 0, Give(Info)) == Restore_TurnedOffWillRestore && p,
          "keep: turned off by a dialogue -> will restore");
    Check(DecideRestore(p, false, false, 10100, 0, Give(Info)) == Restore_Nothing && p, "keep: waits for the dialogue");
    Check(DecideRestore(p, false, false, 10200, 0, Give(Page)) == Restore_Nothing && p, "keep: waits for an open page");
    Check(DecideRestore(p, false, false, 10300, 0, Give(None)) == Restore_SwitchBackOn && !p, "keep: switches back on");

    p = false;
    Check(DecideRestore(p, true, false, 10000, 0, Give(Page)) == Restore_TurnedOffStays && !p,
          "keep: a page alone -> stays off");
    Check(DecideRestore(p, true, false, 10000, 9000, Give(Page)) == Restore_TurnedOffWillRestore,
          "keep: page right after a robbing -> will restore");
    p = false;
    Check(DecideRestore(p, true, false, 9000 + ROB_GRACE, 9000, Give(Page)) == Restore_TurnedOffStays,
          "keep: the robbing grace time ends");
    Check(DecideRestore(p, true, false, 500, 0, Give(None)) == Restore_TurnedOffStays,
          "keep: 'never robbed' is not a fresh robbing");
    Check(DecideRestore(p, true, false, 10000, 9000, Give(Menu)) == Restore_TurnedOffStays, "keep: menu -> stays off");

    p = true;
    Check(DecideRestore(p, true, true, 1, 0, Give(None)) == Restore_PlayerSwitchedOn && !p,
          "keep: the player switched it on with F");
    p = true;
    Check(DecideRestore(p, false, false, 1, 0, Give(Menu)) == Restore_MenuStaysOff && !p,
          "keep: menu opened while waiting");
    Check(DecideRestore(p, false, false, 1, 0, Give(None)) == Restore_Nothing, "keep: off by the player stays off");

    int iAsked = 0;
    DecideRestore(p, true, true, 1, 0, [&] { return ++iAsked, None; });
    Check(iAsked == 0, "keep: the game is not asked while nothing changes");
}

// Lays out a DLL file by RVA, as the loader would, without relocating or running it.
static bool MapFile(std::string const &a_strPath, std::vector<uint8_t> &a_Out, Image &a_Image)
{
    FILE *f = std::fopen(a_strPath.c_str(), "rb");
    if (!f)
        return false;
    std::vector<uint8_t> Raw;
    uint8_t Chunk[65536];
    for (size_t n; (n = std::fread(Chunk, 1, sizeof(Chunk), f)) > 0;)
        Raw.insert(Raw.end(), Chunk, Chunk + n);
    std::fclose(f);
    auto *pNt = reinterpret_cast<IMAGE_NT_HEADERS32 const *>(
        Raw.data() + reinterpret_cast<IMAGE_DOS_HEADER const *>(Raw.data())->e_lfanew);
    a_Out.assign(pNt->OptionalHeader.SizeOfImage, 0);
    std::memcpy(a_Out.data(), Raw.data(), pNt->OptionalHeader.SizeOfHeaders);
    IMAGE_SECTION_HEADER const *s = IMAGE_FIRST_SECTION(pNt);
    for (int i = 0; i < pNt->FileHeader.NumberOfSections; i++, s++)
    {
        size_t n = s->SizeOfRawData < s->Misc.VirtualSize ? s->SizeOfRawData : s->Misc.VirtualSize;
        if (n)
            std::memcpy(a_Out.data() + s->VirtualAddress, Raw.data() + s->PointerToRawData, n);
    }
    a_Image.pData = a_Out.data();
    a_Image.uSize = static_cast<uint32_t>(a_Out.size());
    a_Image.uBase = pNt->OptionalHeader.ImageBase;
    return true;
}

static void TestRealDlls(std::string const &a_strScripts)
{
    std::vector<uint8_t> Data;
    Image Img;
    if (MapFile(a_strScripts + "Script_QuickLoot.dll", Data, Img))
    {
        Match t = FindToggle(Img);
        StealFlags s = FindStealFlags(Img);
        Check(t.iMatches == 1, "real QuickLoot: autoloot toggle found once");
        Check(s.iMatches == 1, "real QuickLoot: steal check found once");
        Check(s.iMatches == 1 && FindAutoLoot(Img, s.uCombat).iMatches == 1, "real QuickLoot: autoloot found once");
    }
    else
        std::printf("[SKIP] Script_QuickLoot.dll not found - not checked\n");
    if (MapFile(a_strScripts + "Script_TimeMultiplier.dll", Data, Img))
    {
        Update u = FindTimeMultiplierUpdate(Img);
        Check(u.iMatches == 1 && u.uUpdate, "real TimeMultiplier: update function found");
    }
    else
        std::printf("[SKIP] Script_TimeMultiplier.dll not found - not checked\n");
}

int main(int argc, char **argv)
{
    TestPatterns();
    TestDecisions();
    TestRestore();
    if (argc > 1)
        TestRealDlls(std::string(argv[1]) + "\\scripts\\");
    std::printf("\n%d checks, %d FAIL\n", g_iChecks, g_iFails);
    return g_iFails;
}
