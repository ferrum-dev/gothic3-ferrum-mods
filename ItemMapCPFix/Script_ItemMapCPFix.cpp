// Script_ItemMapCPFix 1.0.1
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

#include "ItemMapCPFixLogic.h"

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

} // namespace

// Logging for the decisions made in ItemMapCPFixLogic.h.
void itemmapcpfix::OnDecision(bool a_bKept, DWORD a_uValue, DWORD a_uCaller, LONG n)
{
    char strA[96], strB[96];
    if (a_bKept)
    {
        if (n <= 20)
            Log("kept CP match for an unknown caller: [ebp+64h]=%s, text drawn from %s (#%ld)",
                ModuleOf(a_uValue, strA, sizeof(strA)), ModuleOf(a_uCaller, strB, sizeof(strB)), n);
    }
    else if (n <= 20 || n % 100 == 0)
        Log("prevented a false CP match: [ebp+64h]=%08X (not an address), text drawn from %s (#%ld)", a_uValue,
            ModuleOf(a_uCaller, strB, sizeof(strB)), n);
}

namespace
{

using namespace itemmapcpfix;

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
    if (!IsExpectedCode(p, reinterpret_cast<GEU8 const *>(uBase + RVA_MATCH)))
    {
        Log("GUI.dll+52E6C does not contain the expected CP 1.75 code (other CP version, or another mod changed it) "
            "- nothing changed");
        return;
    }
    g_uExpected = uBase + RVA_EXPECTED;
    g_uMatch = uBase + RVA_MATCH;
    g_uNoMatch = uBase + RVA_NO_MATCH;

    DWORD uOld = 0;
    if (!::VirtualProtect(p, 7, PAGE_EXECUTE_READWRITE, &uOld))
    {
        Log("VirtualProtect failed (%lu) - nothing changed", ::GetLastError());
        return;
    }
    WriteJump(p, uBase + RVA_INSERTION, reinterpret_cast<DWORD>(&Stub));
    ::VirtualProtect(p, 7, uOld, &uOld);
    ::FlushInstructionCache(::GetCurrentProcess(), p, 7);
    Log("GUI.dll at %08X: CP caller test at GUI+52E6C now compares the full address (expected %08X = GUI+1DC87)",
        uBase, g_uExpected);
}

} // namespace

extern "C" __declspec(dllexport) gSScriptInit const *GE_STDCALL ScriptInit(void)
{
    g_pLog = std::fopen("ItemMapCPFix.log", "w");
    Log("Script_ItemMapCPFix 1.0.1 - stops false matches of the CP 1.75 GUI insertion that switch ItemMap off");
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
