// Script_ItemMapCPFix 1.0.0
//
// Problem: Community Patch 1.75 inserted code at GUI.dll+52E6C, called from the text drawing function GUI+CFF0.
// It recognises its intended caller by `cmp word [ebp+64h],0DC87h` - only the low 16 bits of a return address,
// because GUI.dll is relocated and the full address changes from run to run. ItemMap 1.9 draws its marker label
// through the same function; in its stack frame [ebp+64h] holds a float (screen coordinate). Roughly once in 65536
// frames its low 16 bits are DC87, the insertion then follows garbage pointers, faults, and ItemMap's __except
// counts the fault; after 3 faults ItemMap switches itself off until the game is restarted (U does nothing).
//
// Observed in the running game (ItemMapDiag 1.3, 2.7 million calls): the only real match is GUI.dll+1DC87
// (CFF0 called from GUI+BB83); the false matches come from ItemMap (CFF0 called from GFC+022D1).
//
// Fix: in memory only (no file is changed) the first 7 bytes of the insertion are replaced by a jump to Stub, which
// executes the same 3 instructions and then makes the same decision with a stricter test:
//   low word != DC87                          -> "no match" branch (GUI+52E7B), exactly as before
//   [ebp+64h] == GUI base + 1DC87             -> "match" branch    (GUI+52E93), exactly as before
//   [ebp+64h] is a return address into code   -> "match" branch, logged (keeps CP behaviour for unknown callers)
//   anything else (e.g. ItemMap's float)      -> "no match" branch, logged
// If the bytes at GUI+52E6C are not the expected CP 1.75 bytes, nothing is changed.

#include <g3sdk/Game.h>
#include <g3sdk/Script.h>

#include <cstdarg>
#include <cstdio>
#include <cstring>

namespace
{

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

DWORD const RVA_INSERTION = 0x52E6C;
DWORD const RVA_MATCH = 0x52E93;    // `cmp word [ebp+64h],0DC87h; jne ...` - the branch taken on a match
DWORD const RVA_NO_MATCH = 0x52E7B; // `cmp word [ebp+24h],7AF3h` - the branch taken when the low word differs
DWORD const RVA_EXPECTED = 0x1DC87; // return address after `call GUI+BFC0` at GUI+1DC82

DWORD g_uGui = 0;
DWORD g_uExpected = 0;
DWORD g_uMatch = 0;
DWORD g_uNoMatch = 0;
volatile LONG g_lRejected = 0;
volatile LONG g_lAcceptedOther = 0;

// A return address points into executable image memory and is preceded by a call instruction.
// Only VirtualQuery is used (no loader lock); the bytes are read only after the region has been checked.
bool IsReturnAddress(DWORD a_uValue)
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
    GEU8 const *b = reinterpret_cast<GEU8 const *>(a_uValue - 7);
    return b[2] == 0xE8 /* call rel32 */ || b[5] == 0xFF /* call reg */ || b[4] == 0xFF /* call [reg+d8] */ ||
           b[1] == 0xFF /* call [mem] / [reg+d32] */;
}

char const *ModuleOf(DWORD a_uAddress, char *a_strBuffer, size_t a_uSize)
{
    MEMORY_BASIC_INFORMATION mbi;
    char strPath[MAX_PATH];
    if (a_uAddress >= 0x10000 && ::VirtualQuery(reinterpret_cast<LPCVOID>(a_uAddress), &mbi, sizeof(mbi)) &&
        mbi.Type == MEM_IMAGE &&
        ::GetModuleFileNameA(static_cast<HMODULE>(mbi.AllocationBase), strPath, MAX_PATH))
    {
        char const *p = std::strrchr(strPath, '\\');
        std::snprintf(a_strBuffer, a_uSize, "%s+%05X", p ? p + 1 : strPath,
                      a_uAddress - reinterpret_cast<DWORD>(mbi.AllocationBase));
    }
    else
        std::snprintf(a_strBuffer, a_uSize, "%08X", a_uAddress);
    return a_strBuffer;
}

// Called only when the low word is DC87 but the value is not GUI+1DC87. Returns 1 = match, 0 = no match.
// [ebp+64h] and [ebp+4] are readable: the stub has just read [ebp+64h], and [ebp+4] is CFF0's own return address.
DWORD __stdcall Decide(DWORD a_uEbp)
{
    DWORD uValue = *reinterpret_cast<DWORD const *>(a_uEbp + 0x64);
    DWORD uCaller = *reinterpret_cast<DWORD const *>(a_uEbp + 4);
    char strA[96], strB[96];
    if (IsReturnAddress(uValue))
    {
        LONG n = ::InterlockedIncrement(&g_lAcceptedOther);
        if (n <= 20)
            Log("kept CP match for an unknown caller: [ebp+64h]=%s, text drawn from %s (#%ld)",
                ModuleOf(uValue, strA, sizeof(strA)), ModuleOf(uCaller, strB, sizeof(strB)), n);
        return 1;
    }
    LONG n = ::InterlockedIncrement(&g_lRejected);
    if (n <= 20 || n % 100 == 0)
        Log("prevented a false CP match: [ebp+64h]=%08X (not an address), text drawn from %s (#%ld)", uValue,
            ModuleOf(uCaller, strB, sizeof(strB)), n);
    return 0;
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

void Install()
{
    HMODULE hGui = ::GetModuleHandleA("GUI.dll");
    if (!hGui)
    {
        Log("GUI.dll is not loaded - nothing changed");
        return;
    }
    DWORD uBase = reinterpret_cast<DWORD>(hGui);
    GEU8 *p = reinterpret_cast<GEU8 *>(uBase + RVA_INSERTION);
    static GEU8 const s_arrExpected[] = {
        0x60,                               // pushad
        0x31, 0xC9,                         // xor ecx,ecx
        0x8B, 0x54, 0xE4, 0x28,             // mov edx,[esp+28h]
        0x66, 0x81, 0x7D, 0x64, 0x87, 0xDC, // cmp word [ebp+64h],0DC87h
        0x74, 0x18,                         // je GUI+52E93
        0x66, 0x81, 0x7D, 0x24, 0xF3, 0x7A, // cmp word [ebp+24h],7AF3h  (GUI+52E7B)
    };
    static GEU8 const s_arrMatchBranch[] = {0x66, 0x81, 0x7D, 0x64, 0x87, 0xDC, 0x75}; // GUI+52E93
    if (std::memcmp(p, s_arrExpected, sizeof(s_arrExpected)) != 0 ||
        std::memcmp(reinterpret_cast<void const *>(uBase + RVA_MATCH), s_arrMatchBranch, sizeof(s_arrMatchBranch)) != 0)
    {
        Log("GUI.dll+52E6C does not contain the expected CP 1.75 code (other CP version, or another mod changed it) "
            "- nothing changed");
        return;
    }
    g_uGui = uBase;
    g_uExpected = uBase + RVA_EXPECTED;
    g_uMatch = uBase + RVA_MATCH;
    g_uNoMatch = uBase + RVA_NO_MATCH;

    DWORD uOld = 0;
    if (!::VirtualProtect(p, 7, PAGE_EXECUTE_READWRITE, &uOld))
    {
        Log("VirtualProtect failed (%lu) - nothing changed", ::GetLastError());
        return;
    }
    DWORD uRel = reinterpret_cast<DWORD>(&Stub) - (uBase + RVA_INSERTION + 5);
    p[0] = 0xE9;
    std::memcpy(p + 1, &uRel, 4);
    p[5] = 0x90;
    p[6] = 0x90;
    ::VirtualProtect(p, 7, uOld, &uOld);
    ::FlushInstructionCache(::GetCurrentProcess(), p, 7);
    Log("GUI.dll at %08X: CP caller test at GUI+52E6C now compares the full address (expected %08X = GUI+1DC87)",
        uBase, g_uExpected);
}

} // namespace

extern "C" __declspec(dllexport) gSScriptInit const *GE_STDCALL ScriptInit(void)
{
    g_pLog = std::fopen("ItemMapCPFix.log", "w");
    Log("Script_ItemMapCPFix 1.0.0 - stops false matches of the CP 1.75 GUI insertion that switch ItemMap off");
    // The jump in GUI.dll points into this DLL, so it must stay loaded until the process ends.
    HMODULE hSelf = nullptr;
    if (!::GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN,
                              reinterpret_cast<LPCSTR>(&ScriptInit), &hSelf))
        Log("pin FAILED (%lu) - nothing changed, to avoid a crash at exit", ::GetLastError());
    else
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
