// Guard 5 of Script_StaleEntityGuard: the code that eCEntityProxy::GetEntity+11 jumps to (see StaleEntityGuardLogic.h
// for the patched bytes). Kept in its own header so that tests\StaleEntityGuardLogicTest.cpp runs this exact stub on
// fake entities. Include it in ONE file per binary: it defines the stub and its variables.
// The includer defines CheckProxyEntity (the DLL: the real check; the test: a stand-in).
#pragma once

#include <windows.h>

namespace staleentityguard
{

// Filled by InstallProxyGuard (plain copies for the asm fast path).
DWORD g_uEngB = 0, g_uEngE = 0, g_uGameB = 0, g_uGameE = 0;
DWORD g_uProxyUse = 0, g_uProxyResolve = 0, g_uProxyNull = 0;

// Slow path (vtable outside Engine/Game, or a pointer the fast path must not read). 1 = return the entity,
// 0 = return NULL. Must read the entity only under __try.
DWORD __stdcall CheckProxyEntity(DWORD a_uEntity, DWORD a_uReturn);

// Entered by `jmp` from GetEntity+11: edi = cached eCEntity *, esi = proxy, [esp] = saved edi, [esp+4] = saved esi,
// [esp+8] = return address. Live entities (vtable in Engine/Game) take the fast path: no call, no system call.
// 1.4.1: a pointer below 64 KB goes to the guarded slow path instead of being read here (1.4.0 read [edi] at once,
// so such a value faulted inside this stub instead of inside the caller).
__declspec(naked) void Guard5()
{
    __asm {
        test edi, edi
        jz resolve
        cmp edi, 10000h          ; 1.4.1: below 64 KB nothing is mapped
        jb slow
        mov eax, dword ptr [edi]
        cmp eax, dword ptr [g_uEngB]
        jb notengine
        cmp eax, dword ptr [g_uEngE]
        jb use
    notengine:
        cmp eax, dword ptr [g_uGameB]
        jb slow
        cmp eax, dword ptr [g_uGameE]
        jb use
    slow:
        push dword ptr [esp+8]
        push edi
        call CheckProxyEntity
        test eax, eax
        jnz use
        xor eax, eax
        jmp dword ptr [g_uProxyNull]
    use:
        jmp dword ptr [g_uProxyUse]
    resolve:
        lea ecx, [esi+8]
        jmp dword ptr [g_uProxyResolve]
    }
}

} // namespace staleentityguard
