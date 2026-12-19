// Script_AlwaysSteal 1.0.0
//
// Pickpocketing always succeeds (100%). Community Patch Script_Game.dll rolls rand(0..99) against
// 85 + Thief/2 - min(NPC level, 50); the failure branch is one conditional jump (jle). In memory only (no file is
// changed) that jle is replaced with jmp, so the failure branch never runs. The site is found by a byte signature
// (exactly one match required), so another Script_Game.dll version or another mod's build is left untouched.

#include <g3sdk/Game.h>
#include <g3sdk/Script.h>

#include <cstdarg>
#include <cstdio>

#include "AlwaysStealLogic.h"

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

void Install()
{
    HMODULE hGame = ::GetModuleHandleA("Script_Game.dll");
    if (!hGame)
    {
        Log("Script_Game.dll is not loaded yet - loading it");
        hGame = ::LoadLibraryA("Script_Game.dll");
    }
    if (!hGame)
    {
        Log("Script_Game.dll not found - nothing changed");
        return;
    }
    uint8_t const *pBase = reinterpret_cast<uint8_t const *>(hGame);
    IMAGE_DOS_HEADER const *pDos = reinterpret_cast<IMAGE_DOS_HEADER const *>(pBase);
    IMAGE_NT_HEADERS const *pNt = reinterpret_cast<IMAGE_NT_HEADERS const *>(pBase + pDos->e_lfanew);
    IMAGE_SECTION_HEADER const *pSec = IMAGE_FIRST_SECTION(pNt);

    size_t nMatches = 0;
    uint8_t const *pJump = nullptr;
    alwayssteal::State state = alwayssteal::State::Original;
    for (WORD i = 0; i < pNt->FileHeader.NumberOfSections; i++)
    {
        if (!(pSec[i].Characteristics & IMAGE_SCN_CNT_CODE))
            continue;
        size_t len = pSec[i].Misc.VirtualSize;
        uint8_t const *pFound = nullptr;
        alwayssteal::State s = alwayssteal::State::Original;
        size_t n = alwayssteal::Find(pBase + pSec[i].VirtualAddress, len, pFound, s);
        if (n)
        {
            nMatches += n;
            pJump = pFound;
            state = s;
        }
    }
    switch (alwayssteal::Decide(nMatches, state))
    {
    case alwayssteal::Decision::NotFound:
        Log("pickpocket check not found in Script_Game.dll (other version?) - nothing changed");
        return;
    case alwayssteal::Decision::Ambiguous:
        Log("pickpocket check found %u times (need exactly 1) - nothing changed", static_cast<unsigned>(nMatches));
        return;
    case alwayssteal::Decision::AlreadyPatched:
        Log("Script_Game.dll+%05X is already jmp (patched in the file?) - pickpocketing is 100%%, nothing to do",
            static_cast<unsigned>(pJump - pBase));
        return;
    case alwayssteal::Decision::Patch:
        break;
    }
    DWORD uOld = 0;
    BYTE *p = const_cast<BYTE *>(pJump);
    if (!::VirtualProtect(p, 1, PAGE_EXECUTE_READWRITE, &uOld))
    {
        Log("VirtualProtect failed (%lu) - nothing changed", ::GetLastError());
        return;
    }
    *p = alwayssteal::OP_JMP;
    ::VirtualProtect(p, 1, uOld, &uOld);
    ::FlushInstructionCache(::GetCurrentProcess(), p, 1);
    Log("Script_Game.dll at %08X: jle -> jmp at +%05X - pickpocketing now always succeeds", reinterpret_cast<DWORD>(hGame),
        static_cast<unsigned>(pJump - pBase));
}

} // namespace

extern "C" __declspec(dllexport) gSScriptInit const *GE_STDCALL ScriptInit(void)
{
    g_pLog = std::fopen("AlwaysSteal.log", "w");
    Log("Script_AlwaysSteal 1.0.0 - pickpocketing always succeeds");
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
