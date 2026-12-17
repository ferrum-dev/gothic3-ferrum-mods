// Offline test for AutoLoadLogic.h. Argument (optional): the game folder - then the search also runs on the real
// Game.dll file. Exit code = number of failed checks. Run: ctest -C Release in mod\build.

#define _CRT_SECURE_NO_WARNINGS

#include "AutoLoadLogic.h"

#include <windows.h>

#include <cstdio>
#include <string>
#include <vector>

using namespace autoload;

static int g_iFails = 0, g_iChecks = 0;

static void Check(bool a_bOk, char const *a_strWhat)
{
    ++g_iChecks;
    if (!a_bOk)
        ++g_iFails;
    std::printf("[%s] %s\n", a_bOk ? "PASS" : "FAIL", a_strWhat);
}

// A small fake code section: LoadGame at 0x40, getter at 0x20, the string push inside LoadGame.
uint32_t const VA = 0x20000000, STRING_VA = 0x20100000, GETTER = VA + 0x20;

static void Put32(std::vector<uint8_t> &c, uint32_t a_uAt, uint32_t a_u)
{
    std::memcpy(&c[a_uAt], &a_u, 4);
}

static void PutCall(std::vector<uint8_t> &c, uint32_t a_uAt, uint32_t a_uTargetOffset)
{
    c[a_uAt] = 0xE8;
    Put32(c, a_uAt + 1, a_uTargetOffset - (a_uAt + 5));
}

static void PutCaller(std::vector<uint8_t> &c, uint32_t a_uAt, uint32_t a_uGetter)
{
    PutCall(c, a_uAt, a_uGetter); // call GetFM
    c[a_uAt + 5] = 0x50;          // push eax
    PutCall(c, a_uAt + 6, 0x40);  // call LoadGame
}

static std::vector<uint8_t> Code()
{
    std::vector<uint8_t> c(0x400, 0xCC);
    c[0x40] = 0x55, c[0x41] = 0x8B, c[0x42] = 0xEC;
    c[0x60] = 0x68;
    Put32(c, 0x61, STRING_VA);
    PutCaller(c, 0x200, 0x20);
    PutCaller(c, 0x240, 0x20);
    return c;
}

static EFind Find(std::vector<uint8_t> const &c, SFound &a_Found, int *a_pSkipped = nullptr)
{
    SCode Code;
    Code.pText = c.data();
    Code.uSize = static_cast<uint32_t>(c.size());
    Code.uVa = VA;
    return FindLoadGame(Code, STRING_VA, a_Found, [&](uint32_t) {
        if (a_pSkipped)
            ++*a_pSkipped;
    });
}

static void TestFind()
{
    SFound f;
    std::vector<uint8_t> c = Code();
    Check(Find(c, f) == Find_Ok && f.uFunc == 0x40 && f.uGetter == GETTER && f.iCalls == 2,
          "find: function, getter and both callers");

    f = SFound();
    c = Code();
    c[0x300] = 0x68;
    Put32(c, 0x301, STRING_VA);
    Check(Find(c, f) == Find_PushedTwice, "find: string pushed twice -> disabled");

    f = SFound();
    c = Code();
    c[0x60] = 0x90;
    Check(Find(c, f) == Find_NoPush, "find: nobody pushes the string");

    f = SFound();
    c = Code();
    c[0x40] = 0xCC;
    Check(Find(c, f) == Find_NoFunctionStart, "find: no prologue before the push");

    f = SFound();
    c = Code();
    c[0x3F] = 0x00;
    Check(Find(c, f) == Find_NoFunctionStart, "find: prologue without padding before it is not a start");

    f = SFound();
    c = Code();
    PutCaller(c, 0x240, 0x28);
    Check(Find(c, f) == Find_DifferentGetters && f.uOtherGetter == VA + 0x28, "find: two different getters");

    f = SFound();
    c = Code();
    c[0x245] = 0x51; // push ecx instead of push eax
    int iSkipped = 0;
    Check(Find(c, f, &iSkipped) == Find_Ok && iSkipped == 1 && f.iCalls == 2,
          "find: a call of another shape is skipped");

    f = SFound();
    c = Code();
    c[0x205] = 0x51, c[0x245] = 0x51;
    Check(Find(c, f) == Find_NoGetter && f.iCalls == 2, "find: no usable caller");
}

static void TestSaves()
{
    Check(IsSaveHeader("QuickSave.g3savcpx", false), "save: header file");
    Check(!IsSaveHeader("QuickSave.g3savcpxdat", false) && !IsSaveHeader("A.g3savDAT", false),
          "save: data part is not a header, any case");
    Check(!IsSaveHeader("old.g3sav", true), "save: a folder is not a save");
    char strName[] = "G3_World_01.0554.g3savcpx";
    StripExtension(strName);
    Check(!std::strcmp(strName, "G3_World_01.0554"), "save: only the last extension is removed");
    char strBare[] = "QuickSave";
    StripExtension(strBare);
    Check(!std::strcmp(strBare, "QuickSave"), "save: a name without extension stays");
}

static void TestSettings()
{
    Check(!ParseEnabled("false") && !ParseEnabled("NO") && !ParseEnabled("0"), "Enabled: the three ways to say no");
    Check(ParseEnabled("true") && ParseEnabled("") && ParseEnabled("garbage"), "Enabled: anything else is yes");
    Check(ParseBypassKey("ctrl") == VK_CONTROL && ParseBypassKey("Control") == VK_CONTROL &&
              ParseBypassKey("ALT") == VK_MENU,
          "BypassKey: Ctrl and Alt");
    Check(ParseBypassKey("Shift") == VK_SHIFT && ParseBypassKey("F5") == VK_SHIFT, "BypassKey: default Shift");
    Check(ClampDelayFrames(0) == 1 && ClampDelayFrames(-5) == 1 && ClampDelayFrames(30) == 30,
          "DelayFrames: at least 1");
}

static void TestWhen()
{
    auto const No = [] { return false; };
    SState s;
    int iLoadAt = 0;
    for (int i = 1; i <= 40 && !iLoadAt; i++)
        if (Step(s, true, 30, No).bLoad)
            iLoadAt = i;
    Check(iLoadAt == 30, "when: loads after DelayFrames frames of the menu");

    s = SState();
    for (int i = 0; i < 10; i++)
        Step(s, true, 30, No);
    Check(Step(s, false, 30, No).iDetachedAfter == 10 && s.iMenuFrames == 0, "when: detached menu starts over");

    s = SState();
    int iAsked = 0;
    for (int i = 0; i < 5; i++)
        Step(s, true, 30, [&] { return ++iAsked, false; });
    Check(iAsked == 1, "when: 'game running' is asked only on the first menu frame");

    s = SState();
    SStep r = Step(s, true, 1, [] { return true; });
    Check(r.bAlreadyRunning && !r.bLoad && s.bDone, "when: a running game is left alone");
    Check(!Step(s, true, 1, No).bLoad && s.uFrame == 1, "when: nothing happens once done");

    s = SState();
    s.uFrame = GiveUpFrame;
    Check(Step(s, false, 30, No).bGaveUp && s.bDone, "when: gives up without a main menu");

    s = SState();
    Step(s, true, 1, No);
    s.iAttempts = 1, s.bDone = true;
    Check(ScheduleRetry(s, false, false) && !s.bDone, "retry: after a refusal");
    iLoadAt = 0;
    for (int i = 0; i < 100 && !iLoadAt; i++)
        if (Step(s, true, 1, No).bLoad)
            iLoadAt = static_cast<int>(s.uFrame);
    Check(iLoadAt == 1 + RetryFrames, "retry: waits RetryFrames");

    s = SState();
    s.iAttempts = 1, s.bDone = true;
    Check(!ScheduleRetry(s, true, false) && s.bDone, "retry: not after success");
    Check(!ScheduleRetry(s, false, true) && s.bDone, "retry: not after an exception");
    s.iAttempts = MaxAttempts;
    Check(!ScheduleRetry(s, false, false) && s.bDone, "retry: not more than MaxAttempts");
}

// The same search on the Game.dll file of this installation (addresses as linked, not relocated).
static void TestRealGame(std::string const &a_strPath)
{
    HMODULE h = ::LoadLibraryExA(a_strPath.c_str(), nullptr, LOAD_LIBRARY_AS_IMAGE_RESOURCE);
    if (!h)
    {
        std::printf("[SKIP] %s not found - the real Game.dll was not checked\n", a_strPath.c_str());
        return;
    }
    // LOAD_LIBRARY_AS_IMAGE_RESOURCE maps the sections by RVA without relocating or running anything.
    uint8_t const *pBase = reinterpret_cast<uint8_t const *>(reinterpret_cast<uintptr_t>(h) & ~uintptr_t(3));
    IMAGE_NT_HEADERS32 const *pNt = reinterpret_cast<IMAGE_NT_HEADERS32 const *>(
        pBase + reinterpret_cast<IMAGE_DOS_HEADER const *>(pBase)->e_lfanew);
    // The mapped header holds the preferred base only if the file was not rebased while mapping: read the file.
    uint32_t uImageBase = 0;
    FILE *pFile = std::fopen(a_strPath.c_str(), "rb");
    if (pFile)
    {
        IMAGE_DOS_HEADER Dos;
        IMAGE_NT_HEADERS32 Nt;
        if (std::fread(&Dos, sizeof(Dos), 1, pFile) == 1 && !std::fseek(pFile, Dos.e_lfanew, SEEK_SET) &&
            std::fread(&Nt, sizeof(Nt), 1, pFile) == 1)
            uImageBase = Nt.OptionalHeader.ImageBase;
        std::fclose(pFile);
    }
    uint32_t uSize = pNt->OptionalHeader.SizeOfImage;
    std::vector<uint8_t> Text;
    uint32_t uTextRva = 0;
    IMAGE_SECTION_HEADER const *pSec = IMAGE_FIRST_SECTION(pNt);
    for (int i = 0; i < pNt->FileHeader.NumberOfSections; i++, pSec++)
        if (!std::memcmp(pSec->Name, ".text", 5))
        {
            uTextRva = pSec->VirtualAddress;
            Text.assign(pBase + uTextRva, pBase + uTextRva + pSec->Misc.VirtualSize);
        }
    char const *strMsg = "gCHUDFileManager::LoadGame -> Main menu is not attached.";
    size_t uLen = std::strlen(strMsg) + 1;
    uint32_t uString = 0;
    for (uint32_t i = 0; i + uLen <= uSize && !uString;)
    {
        MEMORY_BASIC_INFORMATION mbi;
        if (!::VirtualQuery(pBase + i, &mbi, sizeof(mbi)))
            break;
        uint32_t uEnd = static_cast<uint32_t>(static_cast<uint8_t *>(mbi.BaseAddress) + mbi.RegionSize - pBase);
        if (uEnd > uSize)
            uEnd = uSize;
        if (mbi.State == MEM_COMMIT && !(mbi.Protect & (PAGE_NOACCESS | PAGE_GUARD)))
            for (uint32_t j = i; j + uLen <= uEnd; j++)
                if (!std::memcmp(pBase + j, strMsg, uLen))
                {
                    uString = uImageBase + j;
                    break;
                }
        i = uEnd;
    }
    Check(uImageBase && uString && !Text.empty(), "real Game.dll: code and message string present");

    SCode Code;
    Code.pText = Text.data();
    Code.uSize = static_cast<uint32_t>(Text.size());
    Code.uVa = uImageBase + uTextRva;
    SFound f;
    EFind eResult = FindLoadGame(Code, uString, f, [](uint32_t) {});
    std::printf("       result %d, LoadGame = Game.dll+0x%X, getter = Game.dll+0x%X, %d callers\n", eResult,
                uTextRva + f.uFunc, f.uGetter - uImageBase, f.iCalls);
    Check(eResult == Find_Ok, "real Game.dll: LoadGame and the getter are found");
    ::FreeLibrary(h);
}

int main(int argc, char **argv)
{
    TestFind();
    TestSaves();
    TestSettings();
    TestWhen();
    if (argc > 1)
        TestRealGame(std::string(argv[1]) + "\\Game.dll");
    std::printf("\n%d checks, %d FAIL\n", g_iChecks, g_iFails);
    return g_iFails;
}
