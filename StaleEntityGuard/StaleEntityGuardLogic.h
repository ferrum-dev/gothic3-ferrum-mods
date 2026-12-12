// Engine-free logic of Script_StaleEntityGuard (standard C++ only, unit-tested by tests\StaleEntityGuardLogicTest.cpp).
#pragma once

#include <cstddef>
#include <cstdint>

namespace staleentityguard
{

// Script.dll 1.x, Entity::AttachTo(eCEntity *) (__thiscall, ret 4), offsets from the function entry:
//   +18  85 ED              test ebp, ebp            ; ebp = eCEntity *
//   +1A  0F 84 rel32        je   <null path>         ; entry+1B7: pop edi; mov al,1; pop ebp; ret 4
//   +20  8B 45 00           mov  eax, [ebp]          ; vtable           <- patched: jmp Guard3 + 8x nop
//   +23  8B 90 A0 00 00 00  mov  edx, [eax+0A0h]
//   +29  8B CD              mov  ecx, ebp
//   +2B  FF D2              call edx                 ; crashes here on a deleted entity (EIP 0 / garbage)
//   +2D  84 C0              test al, al              ; <- Guard3 resumes here
uint32_t const ATTACH_PATCH_OFFSET = 0x20;
uint32_t const ATTACH_RESUME_OFFSET = 0x2D;
uint32_t const ATTACH_PATCH_SIZE = ATTACH_RESUME_OFFSET - ATTACH_PATCH_OFFSET; // 13
uint32_t const ATTACH_VTABLE_SLOT = 0xA0;

inline uint8_t const *AttachToExpectedBytes()
{
    static uint8_t const s_arr[0x2F] = {
        0x55, 0x57, 0x68, 0xA8, 0x00, 0x00, 0x00, 0x8B, 0xF9, 0x6A, 0x00, 0x57, 0xE8, 0x00, 0x00, 0x00,
        0x00, 0x8B, 0x6C, 0x24, 0x18, 0x83, 0xC4, 0x0C, 0x85, 0xED, 0x0F, 0x84, 0x00, 0x00, 0x00, 0x00,
        0x8B, 0x45, 0x00, 0x8B, 0x90, 0xA0, 0x00, 0x00, 0x00, 0x8B, 0xCD, 0xFF, 0xD2, 0x84, 0xC0};
    return s_arr;
}
size_t const ATTACH_EXPECTED_SIZE = 0x2F;

// True if a_pCode (the first ATTACH_EXPECTED_SIZE bytes of AttachTo) is the known code. The two rel32 operands
// (call memset at +0D, je at +1C) are not compared: they depend on the build layout, not on the logic.
inline bool MatchesAttachTo(uint8_t const *a_pCode)
{
    uint8_t const *pExpected = AttachToExpectedBytes();
    for (size_t i = 0; i < ATTACH_EXPECTED_SIZE; ++i)
    {
        bool bWildcard = (i >= 0x0D && i < 0x11) || (i >= 0x1C && i < 0x20);
        if (!bWildcard && a_pCode[i] != pExpected[i])
            return false;
    }
    return true;
}

// Target of `je <null path>` at entry+1A, as an absolute address.
inline uint32_t NullPathTarget(uint32_t a_uEntry, uint8_t const *a_pCode)
{
    int32_t iRel = static_cast<int32_t>(static_cast<uint32_t>(a_pCode[0x1C]) | (static_cast<uint32_t>(a_pCode[0x1D]) << 8) |
                                        (static_cast<uint32_t>(a_pCode[0x1E]) << 16) |
                                        (static_cast<uint32_t>(a_pCode[0x1F]) << 24));
    return a_uEntry + 0x20 + static_cast<uint32_t>(iRel);
}

// The 13 bytes written at entry+20: jmp rel32 to the guard, then nops up to the resume point.
inline void BuildPatch(uint32_t a_uEntry, uint32_t a_uGuard, uint8_t (&a_arrOut)[ATTACH_PATCH_SIZE])
{
    uint32_t uRel = a_uGuard - (a_uEntry + ATTACH_PATCH_OFFSET + 5);
    a_arrOut[0] = 0xE9;
    for (int i = 0; i < 4; ++i)
        a_arrOut[1 + i] = static_cast<uint8_t>(uRel >> (8 * i));
    for (uint32_t i = 5; i < ATTACH_PATCH_SIZE; ++i)
        a_arrOut[i] = 0x90;
}

// The jmp patch for any site: jmp rel32 to a_uTarget, then nops up to a_uSize bytes (a_uSize >= 5).
inline void BuildJmp(uint32_t a_uSite, uint32_t a_uTarget, uint8_t *a_pOut, uint32_t a_uSize)
{
    uint32_t uRel = a_uTarget - (a_uSite + 5);
    a_pOut[0] = 0xE9;
    for (int i = 0; i < 4; ++i)
        a_pOut[1 + i] = static_cast<uint8_t>(uRel >> (8 * i));
    for (uint32_t i = 5; i < a_uSize; ++i)
        a_pOut[i] = 0x90;
}

// ---- Guard 4: Game.dll gCProjectile_PS::Shoot -> helper (Game+151E30) that aims at the target's animated visual.
// ge3log41 (11.12.2026 20:42, ghosts in Nordmar): the target entity was already deleted, GetPropertySet(64h)
// returned FFFFFFFF, and eCVisualAnimation_PS::GetActor read [FFFFFFFF+98h] (EIP Engine+888A0).
//   Shoot+DA   E8 rel32            call helper              ; return address Shoot+DF (ge3log41: Game+1522EF)
//   helper+40  85 F6               test esi, esi            ; esi = visual property set  <- jmp Guard4 + 3 nops
//   helper+42  0F 84 rel32         je   <no visual>         ; helper+157: aim at GetWorldPosition of the target
//   helper+48  8B 1D abs32         mov  ebx, [GetActor]     ; <- Guard4 resumes here when the visual is valid
//   helper+4E  8B CE               mov  ecx, esi
uint32_t const SHOOT_CALL_OFFSET = 0xDA;
uint32_t const AIM_SITE_OFFSET = 0x40;
uint32_t const AIM_PATCH_SIZE = 8;
size_t const AIM_EXPECTED_SIZE = 0x10;

// Target of `call rel32` at a_uSite (a_pCode = bytes at a_uSite), 0 if it is not E8.
inline uint32_t CallTarget(uint32_t a_uSite, uint8_t const *a_pCode)
{
    if (a_pCode[0] != 0xE8)
        return 0;
    uint32_t uRel = a_pCode[1] | a_pCode[2] << 8 | a_pCode[3] << 16 | static_cast<uint32_t>(a_pCode[4]) << 24;
    return a_uSite + 5 + uRel;
}

// a_pCode = 16 bytes at helper+40.
inline bool MatchesAimSite(uint8_t const *a_pCode)
{
    static uint8_t const s_arr[AIM_EXPECTED_SIZE] = {0x85, 0xF6, 0x0F, 0x84, 0, 0, 0, 0,
                                                     0x8B, 0x1D, 0, 0, 0, 0, 0x8B, 0xCE};
    for (size_t i = 0; i < AIM_EXPECTED_SIZE; ++i)
    {
        bool bWildcard = (i >= 4 && i < 8) || (i >= 10 && i < 14);
        if (!bWildcard && a_pCode[i] != s_arr[i])
            return false;
    }
    return true;
}

// Absolute target of the `je` at site+2 (a_pCode = bytes at the site).
inline uint32_t AimNoVisualTarget(uint32_t a_uSite, uint8_t const *a_pCode)
{
    uint32_t uRel = a_pCode[4] | a_pCode[5] << 8 | a_pCode[6] << 16 | static_cast<uint32_t>(a_pCode[7]) << 24;
    return a_uSite + 8 + uRel;
}

// ---- Guard 5: Engine.dll eCEntityProxy::GetEntity (both const and non-const export, Engine+5370).
// The proxy holds [proxy+4] -> a cell with the eCEntity *. When an entity is deleted (ghosts in Nordmar) the cell
// still holds the old pointer, so the focus, the HUD (ge3log42), projectiles (ge3log41) and AttachTo (ge3log37/40)
// all got freed memory. Offsets from the entry:
//   +11  85 FF        test edi, edi           ; edi = cached eCEntity *     <- jmp Guard5 + 2 nops (7 bytes)
//   +13  75 23        jne  +38                ; cached pointer: return it
//   +15  8D 4E 08     lea  ecx, [esi+8]       ; no pointer: resolve by GUID
//   +18  FF 15 abs32  call [bCPropertyID::IsValid]   <- Guard5 "resolve" exit
//   +38  8B C7        mov  eax, edi           <- Guard5 "use it" exit
//   +3A  5F 5E C3     pop edi; pop esi; ret   <- Guard5 "deleted" exit with eax = 0
uint32_t const PROXY_PATCH_OFFSET = 0x11;
uint32_t const PROXY_PATCH_SIZE = 7;
uint32_t const PROXY_RESOLVE_OFFSET = 0x18;
uint32_t const PROXY_USE_OFFSET = 0x38;
uint32_t const PROXY_NULL_OFFSET = 0x3A;
size_t const PROXY_EXPECTED_SIZE = 0x3D;

inline bool MatchesProxyGetEntity(uint8_t const *a_pCode)
{
    static uint8_t const s_arr[PROXY_EXPECTED_SIZE] = {
        0x56, 0x8b, 0xf1, 0x8b, 0x46, 0x04, 0x85, 0xc0, 0x57, 0x74, 0x04, 0x8b, 0x38, 0xeb, 0x02, 0x33,
        0xff, 0x85, 0xff, 0x75, 0x23, 0x8d, 0x4e, 0x08, 0xff, 0x15, 0x00, 0x00, 0x00, 0x00, 0x84, 0xc0,
        0x74, 0x16, 0x8b, 0x06, 0x8b, 0x10, 0x8b, 0xce, 0xff, 0xd2, 0x8b, 0xf8, 0x85, 0xff, 0x74, 0x0a,
        0x57, 0x8b, 0xce, 0xe8, 0x00, 0x00, 0x00, 0x00, 0x8b, 0xc7, 0x5f, 0x5e, 0xc3};
    for (size_t i = 0; i < PROXY_EXPECTED_SIZE; ++i)
    {
        bool bWildcard = (i >= 0x1A && i < 0x1E) || (i >= 0x34 && i < 0x38);
        if (!bWildcard && a_pCode[i] != s_arr[i])
            return false;
    }
    return true;
}

struct SRange
{
    uint32_t uBegin = 0;
    uint32_t uEnd = 0;
    bool Contains(uint32_t a_u) const { return a_u >= uBegin && a_u < uEnd; }
};

enum EVerdict
{
    EVerdict_Pass,     // vtable and slot in Engine/Game: a live entity
    EVerdict_PassSlow, // both in some other module image (e.g. an entity class from a mod)
    EVerdict_Reject    // freed / reused memory: pass NULL instead
};

// a_bRead: the vtable and the slot could be read. a_bVtableImage / a_bSlotCode: results of the slow VirtualQuery
// check (only looked at when the fast check fails).
inline EVerdict Judge(bool a_bRead, uint32_t a_uVtable, uint32_t a_uSlot, SRange const &a_Engine, SRange const &a_Game,
                      bool a_bVtableImage, bool a_bSlotCode)
{
    if (!a_bRead)
        return EVerdict_Reject;
    if ((a_Engine.Contains(a_uVtable) || a_Game.Contains(a_uVtable)) &&
        (a_Engine.Contains(a_uSlot) || a_Game.Contains(a_uSlot)))
        return EVerdict_Pass;
    if (a_bVtableImage && a_bSlotCode)
        return EVerdict_PassSlow;
    return EVerdict_Reject;
}

enum EVisual
{
    EVisual_Use,  // a real property set: let Shoot aim at the actor
    EVisual_None, // NULL: the engine's own "no visual" path, nothing to log
    EVisual_Bad   // FFFFFFFF / freed memory: take the "no visual" path and log
};

// a_bRead: [ps] and [[ps]] could be read. A property set of the target (eCVisualAnimation_PS) is an Engine class;
// Game is accepted too.
inline EVisual JudgeVisual(uint32_t a_uPropertySet, bool a_bRead, uint32_t a_uVtable, uint32_t a_uFirstSlot,
                           SRange const &a_Engine, SRange const &a_Game)
{
    if (!a_uPropertySet)
        return EVisual_None;
    if (a_uPropertySet < 0x10000 || a_uPropertySet == 0xFFFFFFFFu || !a_bRead)
        return EVisual_Bad;
    if ((a_Engine.Contains(a_uVtable) || a_Game.Contains(a_uVtable)) &&
        (a_Engine.Contains(a_uFirstSlot) || a_Game.Contains(a_uFirstSlot)))
        return EVisual_Use;
    return EVisual_Bad;
}

// Small cache of vtables outside Engine/Game that the slow check already accepted (so a live entity of an unusual
// class costs no VirtualQuery per GetEntity). Not thread-safe by design: a lost update only costs one more slow check.
struct SVtableCache
{
    static size_t const SIZE = 16;
    uint32_t arr[SIZE] = {};
    size_t uNext = 0;
    bool Has(uint32_t a_u) const
    {
        for (size_t i = 0; i < SIZE; ++i)
            if (arr[i] == a_u && a_u)
                return true;
        return false;
    }
    void Add(uint32_t a_u)
    {
        arr[uNext % SIZE] = a_u;
        uNext++;
    }
};

// For the log: picks up to a_uMax return-address candidates from a stack snapshot. a_arbCode[i] says whether
// a_arrStack[i] points into executable module code; addresses inside a_Skip ranges (Script.dll, this DLL) are left
// out, so the first hit is the mod or engine function that asked for the entity.
inline size_t PickCallers(uint32_t const *a_arrStack, bool const *a_arbCode, size_t a_uCount, SRange const *a_arrSkip,
                          size_t a_uSkipCount, uint32_t *a_arrOut, size_t a_uMax)
{
    size_t n = 0;
    for (size_t i = 0; i < a_uCount && n < a_uMax; ++i)
    {
        if (!a_arbCode[i])
            continue;
        bool bSkip = false;
        for (size_t k = 0; k < a_uSkipCount; ++k)
            bSkip = bSkip || a_arrSkip[k].Contains(a_arrStack[i]);
        if (!bSkip)
            a_arrOut[n++] = a_arrStack[i];
    }
    return n;
}

} // namespace staleentityguard
