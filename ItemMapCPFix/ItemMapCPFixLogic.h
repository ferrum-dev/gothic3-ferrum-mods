// The patch of Script_ItemMapCPFix.dll without the engine: expected bytes, the jump, the stub and its decision.
// Include once per binary. The includer defines itemmapcpfix::OnDecision. Tested by tests\ItemMapCPFixLogicTest.cpp.
#pragma once

#include <windows.h>

#include <cstring>

namespace itemmapcpfix
{

DWORD const RVA_INSERTION = 0x52E6C;
DWORD const RVA_MATCH = 0x52E93;    // `cmp word [ebp+64h],0DC87h; jne ...` - the branch taken on a match
DWORD const RVA_NO_MATCH = 0x52E7B; // `cmp word [ebp+24h],7AF3h` - the branch taken when the low word differs
DWORD const RVA_EXPECTED = 0x1DC87; // return address after `call GUI+BFC0` at GUI+1DC82

DWORD g_uExpected = 0;
DWORD g_uMatch = 0;
DWORD g_uNoMatch = 0;
volatile LONG g_lRejected = 0;
volatile LONG g_lAcceptedOther = 0;

void OnDecision(bool a_bKept, DWORD a_uValue, DWORD a_uCaller, LONG a_lCount);

// The bytes of the CP 1.75 insertion (GUI+52E6C) and of its match branch (GUI+52E93).
inline bool IsExpectedCode(BYTE const *a_pInsertion, BYTE const *a_pMatchBranch)
{
    static BYTE const s_arrExpected[] = {
        0x60,                               // pushad
        0x31, 0xC9,                         // xor ecx,ecx
        0x8B, 0x54, 0xE4, 0x28,             // mov edx,[esp+28h]
        0x66, 0x81, 0x7D, 0x64, 0x87, 0xDC, // cmp word [ebp+64h],0DC87h
        0x74, 0x18,                         // je GUI+52E93
        0x66, 0x81, 0x7D, 0x24, 0xF3, 0x7A, // cmp word [ebp+24h],7AF3h  (GUI+52E7B)
    };
    static BYTE const s_arrMatchBranch[] = {0x66, 0x81, 0x7D, 0x64, 0x87, 0xDC, 0x75};
    return std::memcmp(a_pInsertion, s_arrExpected, sizeof(s_arrExpected)) == 0 &&
           std::memcmp(a_pMatchBranch, s_arrMatchBranch, sizeof(s_arrMatchBranch)) == 0;
}

// jmp rel32 + 2 nop over the first 7 bytes. a_uAt = address the bytes run at.
inline void WriteJump(BYTE *a_p, DWORD a_uAt, DWORD a_uTarget)
{
    DWORD uRel = a_uTarget - (a_uAt + 5);
    a_p[0] = 0xE9;
    std::memcpy(a_p + 1, &uRel, 4);
    a_p[5] = 0x90;
    a_p[6] = 0x90;
}

// A return address points into executable image memory and is preceded by a call instruction.
// Only VirtualQuery is used (no loader lock); the bytes are read only after the region has been checked.
inline bool IsReturnAddress(DWORD a_uValue)
{
    MEMORY_BASIC_INFORMATION mbi;
    if (a_uValue < 0x10000 || !::VirtualQuery(reinterpret_cast<LPCVOID>(a_uValue), &mbi, sizeof(mbi)))
        return false;
    if (mbi.State != MEM_COMMIT || mbi.Type != MEM_IMAGE || (mbi.Protect & (PAGE_GUARD | PAGE_NOACCESS)))
        return false;
    DWORD uProtect = mbi.Protect & 0xFF;
    if (uProtect != PAGE_EXECUTE && uProtect != PAGE_EXECUTE_READ && uProtect != PAGE_EXECUTE_READWRITE &&
        uProtect != PAGE_EXECUTE_WRITECOPY)
        return false;
    if (a_uValue - 7 < reinterpret_cast<DWORD>(mbi.BaseAddress))
        return false;
    BYTE const *b = reinterpret_cast<BYTE const *>(a_uValue - 7);
    return b[2] == 0xE8 /* call rel32 */ || b[5] == 0xFF /* call reg */ || b[4] == 0xFF /* call [reg+d8] */ ||
           b[1] == 0xFF /* call [mem] / [reg+d32] */;
}

// Called only when the low word is DC87 but the value is not GUI+1DC87. Returns 1 = match, 0 = no match.
// [ebp+64h] and [ebp+4] are readable: the stub has just read [ebp+64h], and [ebp+4] is CFF0's own return address.
DWORD __stdcall Decide(DWORD a_uEbp)
{
    DWORD uValue = *reinterpret_cast<DWORD const *>(a_uEbp + 0x64);
    DWORD uCaller = *reinterpret_cast<DWORD const *>(a_uEbp + 4);
    bool bKept = IsReturnAddress(uValue);
    LONG n = ::InterlockedIncrement(bKept ? &g_lAcceptedOther : &g_lRejected);
    OnDecision(bKept, uValue, uCaller, n);
    return bKept ? 1 : 0;
}

__declspec(naked) void Stub()
{
    __asm {
        pushad                          // the 3 replaced instructions, unchanged
        xor ecx, ecx
        mov edx, [esp+28h]
        cmp word ptr [ebp+64h], 0DC87h
        jne no_match
        mov eax, [ebp+64h]              // eax is set again on every path before it is used, and popad restores it
        cmp eax, [g_uExpected]
        je match
        push edx                        // Decide (stdcall) may change eax, ecx, edx
        push ecx
        push ebp
        call Decide
        pop ecx
        pop edx
        test eax, eax
        jz no_match
    match:
        jmp dword ptr [g_uMatch]
    no_match:
        jmp dword ptr [g_uNoMatch]
    }
}

} // namespace itemmapcpfix
