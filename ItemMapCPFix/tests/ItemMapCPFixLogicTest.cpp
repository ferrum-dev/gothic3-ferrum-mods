// Offline test for ItemMapCPFixLogic.h: the real stub runs on a fake stack frame. Argument (optional): the game
// folder - then the expected bytes are also compared with the GUI.dll file. Exit code = number of failed checks.
// Run: ctest -C Release in build.

#include "ItemMapCPFixLogic.h"

#include <intrin.h>

#include <cstdio>
#include <string>

using namespace itemmapcpfix;

static int g_iFails = 0, g_iChecks = 0;

static void Check(bool a_bOk, char const *a_strWhat)
{
    ++g_iChecks;
    if (!a_bOk)
        ++g_iFails;
    std::printf("[%s] %s\n", a_bOk ? "PASS" : "FAIL", a_strWhat);
}

static int g_iDecisions = 0;
static bool g_bLastKept = false;
static DWORD g_uLastCaller = 0;

void itemmapcpfix::OnDecision(bool a_bKept, DWORD, DWORD a_uCaller, LONG)
{
    g_uLastCaller = a_uCaller;
    g_iDecisions++;
    g_bLastKept = a_bKept;
}

// Stand-ins for the two branches of GUI.dll: undo the stub's pushad and report which branch was taken.
__declspec(naked) static void MatchLanding()
{
    __asm {
        popad
        mov eax, 1
        pop ebp
        ret
    }
}

__declspec(naked) static void NoMatchLanding()
{
    __asm {
        popad
        mov eax, 0
        pop ebp
        ret
    }
}

// Enters the stub as the patched GUI.dll does, with ebp = a_pFrame.
__declspec(naked) static int __cdecl RunStub(DWORD * /*a_pFrame*/)
{
    __asm {
        push ebp
        mov ebp, [esp+8]
        jmp Stub
    }
}

static __declspec(noinline) DWORD ReturnAddressOfACall()
{
    return reinterpret_cast<DWORD>(_ReturnAddress());
}

static void TestStub()
{
    DWORD Frame[64] = {}; // [ebp+64h] = Frame[25], [ebp+4] = Frame[1]
    g_uExpected = 0x1234DC87;
    g_uMatch = reinterpret_cast<DWORD>(&MatchLanding);
    g_uNoMatch = reinterpret_cast<DWORD>(&NoMatchLanding);

    Frame[25] = 0x0040BEEF;
    Check(RunStub(Frame) == 0 && g_iDecisions == 0, "stub: low word differs -> no match, nothing decided");
    Frame[25] = g_uExpected;
    Check(RunStub(Frame) == 1 && g_iDecisions == 0, "stub: the real CP caller -> match");
    Frame[25] = 0x4481DC87; // a float-like value with the same low word, as ItemMap's coordinate
    Check(RunStub(Frame) == 0 && g_iDecisions == 1 && !g_bLastKept && g_lRejected == 1,
          "stub: ItemMap's float with low word DC87 -> no match");
}

static void TestDecide()
{
    DWORD Frame[64] = {};
    Frame[1] = 0x00C0FFEE;
    Frame[25] = ReturnAddressOfACall();
    g_iDecisions = 0;
    Check(Decide(reinterpret_cast<DWORD>(Frame)) == 1 && g_bLastKept && g_lAcceptedOther == 1,
          "decide: a real return address of an unknown caller is kept");
    Check(g_uLastCaller == 0x00C0FFEE, "decide: the logged caller is [ebp+4]");
    Frame[25] = reinterpret_cast<DWORD>(Frame);
    Check(Decide(reinterpret_cast<DWORD>(Frame)) == 0 && !g_bLastKept, "decide: a stack address is rejected");

    Check(IsReturnAddress(ReturnAddressOfACall()), "return address: right after a call");
    Check(!IsReturnAddress(0) && !IsReturnAddress(0xFFFF) && !IsReturnAddress(0x4481DC87),
          "return address: null, small and unmapped values");
    static int s_iData = 0;
    Check(!IsReturnAddress(reinterpret_cast<DWORD>(&s_iData)), "return address: image data is not code");
}

// Five 7-byte groups in this exe's code; the address right after each group is tested. Each group ends like exactly
// one of the call forms IsReturnAddress accepts (or none). Never executed.
__declspec(naked) static void CallShapes()
{
    __asm {
        // no call: 90 90 90 90 90 90 90
        _emit 0x90
        _emit 0x90
        _emit 0x90
        _emit 0x90
        _emit 0x90
        _emit 0x90
        _emit 0x90
        // call rel32: 90 90 E8 00 00 00 00
        _emit 0x90
        _emit 0x90
        _emit 0xE8
        _emit 0x00
        _emit 0x00
        _emit 0x00
        _emit 0x00
        // call edx: 90 90 90 90 90 FF D2
        _emit 0x90
        _emit 0x90
        _emit 0x90
        _emit 0x90
        _emit 0x90
        _emit 0xFF
        _emit 0xD2
        // call [eax+10h]: 90 90 90 90 FF 50 10
        _emit 0x90
        _emit 0x90
        _emit 0x90
        _emit 0x90
        _emit 0xFF
        _emit 0x50
        _emit 0x10
        // call [abs32]: 90 FF 15 00 00 00 00
        _emit 0x90
        _emit 0xFF
        _emit 0x15
        _emit 0x00
        _emit 0x00
        _emit 0x00
        _emit 0x00
        ret
    }
}

static void TestCallShapes()
{
    BYTE const *p = reinterpret_cast<BYTE const *>(&CallShapes);
    if (p[0] == 0xE9) // incremental-link thunk
    {
        LONG lRel;
        std::memcpy(&lRel, p + 1, 4);
        p = p + 5 + lRel;
    }
    DWORD uBase = reinterpret_cast<DWORD>(p);
    Check(p[0] == 0x90 && p[9] == 0xE8 && p[35] == 0xC3, "call shapes: the test bytes are where expected");
    Check(!IsReturnAddress(uBase + 7), "return address: code not preceded by a call -> rejected");
    Check(IsReturnAddress(uBase + 14), "return address: after call rel32 (E8)");
    Check(IsReturnAddress(uBase + 21), "return address: after call reg (FF D2)");
    Check(IsReturnAddress(uBase + 28), "return address: after call [reg+d8] (FF 50 xx)");
    Check(IsReturnAddress(uBase + 35), "return address: after call [abs32] (FF 15)");

    // The same bytes in executable memory that is not a module image (JIT, shellcode, heap) do not count.
    BYTE *pMem = static_cast<BYTE *>(::VirtualAlloc(nullptr, 4096, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
    Check(pMem != nullptr, "VirtualAlloc for the non-image check");
    if (pMem)
    {
        std::memcpy(pMem + 64, p, 36);
        Check(!IsReturnAddress(reinterpret_cast<DWORD>(pMem) + 64 + 14) &&
                  !IsReturnAddress(reinterpret_cast<DWORD>(pMem) + 64 + 35),
              "return address: a call in non-image executable memory -> rejected");
        ::VirtualFree(pMem, 0, MEM_RELEASE);
    }
}

static void TestJump()
{
    BYTE b[8] = {1, 2, 3, 4, 5, 6, 7, 8};
    WriteJump(b, 0x10000000, 0x10000105);
    DWORD uRel;
    std::memcpy(&uRel, b + 1, 4);
    Check(b[0] == 0xE9 && uRel == 0x100 && b[5] == 0x90 && b[6] == 0x90, "jump: forward, 7 bytes");
    Check(b[7] == 8, "jump: the 8th byte is untouched");
    WriteJump(b, 0x10000000, 0x0FFFFF00);
    std::memcpy(&uRel, b + 1, 4);
    Check(uRel == static_cast<DWORD>(-0x105), "jump: backward");
}

static void TestRealGui(std::string const &a_strPath)
{
    HMODULE h = ::LoadLibraryExA(a_strPath.c_str(), nullptr, LOAD_LIBRARY_AS_IMAGE_RESOURCE);
    if (!h)
    {
        std::printf("[SKIP] %s not found - the real GUI.dll was not checked\n", a_strPath.c_str());
        return;
    }
    BYTE const *pBase = reinterpret_cast<BYTE const *>(reinterpret_cast<DWORD>(h) & ~3u);
    Check(IsExpectedCode(pBase + RVA_INSERTION, pBase + RVA_MATCH), "real GUI.dll: the expected CP 1.75 code");
    Check(!IsExpectedCode(pBase + RVA_INSERTION + 1, pBase + RVA_MATCH), "real GUI.dll: a shifted place is refused");
    ::FreeLibrary(h);
}

int main(int argc, char **argv)
{
    TestStub();
    TestDecide();
    TestCallShapes();
    TestJump();
    if (argc > 1)
        TestRealGui(std::string(argv[1]) + "\\GUI.dll");
    std::printf("\n%d checks, %d FAIL\n", g_iChecks, g_iFails);
    return g_iFails;
}
