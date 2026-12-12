// Script_StaleEntityGuard 1.4.0
//
// Guard 5 (1.4.0): the root of guards 3/4 and of the HUD crash ge3log42 (Game+A5AD9 -> hash lookup at Game+163594
// with map FFFFFFFF+A8): eCEntityProxy::GetEntity (Engine+5370) handed out the cached pointer of a deleted entity.
// GetEntity+11 now jumps to Guard5: vtable in Engine/Game = fast path; otherwise checked, and a deleted entity
// makes GetEntity return NULL (the normal "entity not present" answer every caller handles).
//
// Guard 4 (1.3.0): gCProjectile_PS::Shoot aimed at a deleted target (ge3log41, ghosts in Nordmar): its visual
// property set was FFFFFFFF and GetActor crashed. Garbage visuals now take the engine's own "no visual" path
// (aim at the target's world position). See StaleEntityGuardLogic.h.
//
// Guard 3 (1.2.0): the same dead-entity crash also comes from outside Script_Game.dll. ge3log37/40 (11.12.2026,
// Nordmar, killing ghosts near the protective circle): PSFocus::GetFocusEntity() (Script.dll+55F0) -> Entity ctor
// (Script.dll+13C70) -> AttachTo -> call [vtable+A0h] with vtable 1008D194 (freed memory, reused) -> EIP 00000000.
// Those calls stay inside Script.dll (no import to redirect), and any script mod (ResistanceHUD, StatBarValues,
// QuickLoot, NewBalance, ...) may ask for the focus entity while it is being deleted. So AttachTo itself is patched:
// its virtual call at Script.dll AttachTo+20h jumps to Guard3, which does the check and either makes the original
// call or takes AttachTo's own "no entity" path (empty Entity, returns true). Logic: StaleEntityGuardLogic.h.
//
// Guard 2 (1.1.0): Community Patch inserted code into Game.dll (Game+7BCAE, called from gCNPCAdmin::TickNPCs for
// the player) that applies gradual potion regeneration: 6 slots at Gothic3.exe 427D00h (HP/MP/SP, 18h bytes each).
// For a slot it takes the player's attribute array [ebx+4], and if attribute->[+4] matches the slot key it calls
// gCAttribute::SetValue (Game+1838A0) at Game+7BD1F. On 07.12.2026 18:40 the "attribute" was not one ([ecx]=16h)
// and SetValue's virtual call faulted (ge3log33: AV at Game.dll+1838AC, read 00000092).
// Fix: the `call SetValue` at Game+7BD1F is redirected to Guard2, which calls SetValue only if the object's vtable
// and vtable slot 7Ch lie in Game.dll; otherwise that one tick of regeneration is skipped and logged.
//
// Problem: in combat the engine calls the script callback GetCombatMoveLength (Script_Game.dll+AA270). When the
// caller passes no "other" entity, the callback takes gCScriptProcessingUnit::GetOtherEntity() and gives it to
// Entity::AttachTo (Script.dll). Sometimes that entity has already been deleted (its memory freed): AttachTo makes a
// virtual call through its vtable ([vtable+A0h]) and jumps to garbage (EIP 00000000 / 00000005 / random).
// Gothic 3 then shows "EXCEPTION_ACCESS_VIOLATION in module <UNKNOWN>" (ge3log, call stack Script.dll+13EAD <-
// Script_Game.dll+AA2DD). Seen 4 times 05.12-07.12.2026.
//
// Fix: in memory only (no file is changed) the import of Entity::AttachTo in Script_Game.dll is redirected to Guard.
// All 577 script functions in Script_Game.dll attach their self/other entities through that import. Guard checks
// the eCEntity pointer before passing it on:
//   - its memory can be read, its vtable lies in Engine.dll or Game.dll (fast path) or, otherwise, in some loaded
//     module image (slow path, VirtualQuery), and vtable entry A0h (the one AttachTo calls) points into module code;
//   - if not, AttachTo gets NULL instead, exactly as when there is no "other" entity: the script function sees an
//     empty Entity and continues (GetCombatMoveLength does not even use it).
// Valid entities take only a few instructions. Every rejection is logged (first 50, then every 100th).
//
// The import now points into this DLL, so the DLL is pinned and stays loaded until the process ends.

#include <g3sdk/Game.h>
#include <g3sdk/Script.h>

#include "StaleEntityGuardLogic.h"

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

char const *const ATTACH_TO_NAME = "?AttachTo@Entity@@QAE_NPAVeCEntity@@@Z";
DWORD const VTABLE_SLOT = 0xA0; // Script.dll+13E9F: mov edx,[eax+0A0h]; call edx

using staleentityguard::SRange;

SRange g_Engine, g_Game, g_Script, g_Self;
DWORD g_uScriptGame = 0;
DWORD g_pfnAttachTo = 0; // what the import pointed to before (normally Script.dll's AttachTo)
volatile LONG g_lRejected = 0;
volatile LONG g_lSlowAccepted = 0;

SRange ImageRange(HMODULE a_hModule)
{
    SRange r;
    if (!a_hModule)
        return r;
    BYTE const *p = reinterpret_cast<BYTE const *>(a_hModule);
    auto const *pDos = reinterpret_cast<IMAGE_DOS_HEADER const *>(p);
    auto const *pNt = reinterpret_cast<IMAGE_NT_HEADERS32 const *>(p + pDos->e_lfanew);
    r.uBegin = reinterpret_cast<DWORD>(p);
    r.uEnd = r.uBegin + pNt->OptionalHeader.SizeOfImage;
    return r;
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

bool IsImage(DWORD a_uAddress, bool a_bExecutable)
{
    MEMORY_BASIC_INFORMATION mbi;
    if (a_uAddress < 0x10000 || !::VirtualQuery(reinterpret_cast<LPCVOID>(a_uAddress), &mbi, sizeof(mbi)))
        return false;
    if (mbi.State != MEM_COMMIT || mbi.Type != MEM_IMAGE || (mbi.Protect & (PAGE_GUARD | PAGE_NOACCESS)))
        return false;
    if (!a_bExecutable)
        return true;
    DWORD uProtect = mbi.Protect & 0xFF;
    return uProtect == PAGE_EXECUTE || uProtect == PAGE_EXECUTE_READ || uProtect == PAGE_EXECUTE_READWRITE ||
           uProtect == PAGE_EXECUTE_WRITECOPY;
}

// Reads the vtable and the slot AttachTo calls. Returns false if the memory cannot be read.
// Kept separate: __try cannot be used in a function that needs C++ unwinding.
bool ReadVtable(DWORD a_uEntity, DWORD &a_uVtable, DWORD &a_uSlot)
{
    __try
    {
        a_uVtable = *reinterpret_cast<DWORD const volatile *>(a_uEntity);
        if (a_uVtable < 0x10000)
            return false;
        a_uSlot = *reinterpret_cast<DWORD const volatile *>(a_uVtable + VTABLE_SLOT);
        return true;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return false;
    }
}

// Fills a_strOut with "from X" for the log. Guard 1 knows its caller; Guard 3 scans the stack.
typedef void (*FDescribeCaller)(DWORD a_uContext, char *a_strOut, size_t a_uSize);

void DescribeReturn(DWORD a_uReturn, char *a_strOut, size_t a_uSize)
{
    char str[96];
    std::snprintf(a_strOut, a_uSize, "from %s", ModuleOf(a_uReturn, str, sizeof(str)));
}

// Up to 3 code addresses found on the stack, Script.dll and this DLL left out.
void DescribeStack(DWORD a_uStack, char *a_strOut, size_t a_uSize)
{
    size_t const COUNT = 48;
    uint32_t arrStack[COUNT] = {};
    bool arbCode[COUNT] = {};
    __try
    {
        for (size_t i = 0; i < COUNT; ++i)
            arrStack[i] = reinterpret_cast<uint32_t const volatile *>(a_uStack)[i];
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
    }
    for (size_t i = 0; i < COUNT; ++i)
        arbCode[i] = IsImage(arrStack[i], true);
    SRange arrSkip[2] = {g_Script, g_Self};
    uint32_t arrCallers[3] = {};
    size_t n = staleentityguard::PickCallers(arrStack, arbCode, COUNT, arrSkip, 2, arrCallers, 3);
    int iLen = std::snprintf(a_strOut, a_uSize, "via Script.dll, stack:");
    for (size_t i = 0; i < n && iLen > 0 && static_cast<size_t>(iLen) < a_uSize; ++i)
    {
        char str[96];
        iLen += std::snprintf(a_strOut + iLen, a_uSize - iLen, " %s", ModuleOf(arrCallers[i], str, sizeof(str)));
    }
    if (n == 0 && iLen > 0 && static_cast<size_t>(iLen) < a_uSize)
        std::snprintf(a_strOut + iLen, a_uSize - iLen, " (no caller found)");
}

// 1 = pass the entity on, 0 = replace it with NULL.
DWORD CheckEntity(DWORD a_uEntity, FDescribeCaller a_pfnDescribe, DWORD a_uContext)
{
    if (!a_uEntity)
        return 1;
    DWORD uVtable = 0, uSlot = 0;
    bool bRead = a_uEntity >= 0x10000 && ReadVtable(a_uEntity, uVtable, uSlot);
    if (bRead && (g_Engine.Contains(uVtable) || g_Game.Contains(uVtable)) &&
        (g_Engine.Contains(uSlot) || g_Game.Contains(uSlot)))
        return 1; // fast path, no system calls
    bool bVtableImage = bRead && IsImage(uVtable, false);
    bool bSlotCode = bRead && IsImage(uSlot, true);
    staleentityguard::EVerdict eVerdict =
        staleentityguard::Judge(bRead, uVtable, uSlot, g_Engine, g_Game, bVtableImage, bSlotCode);
    if (eVerdict == staleentityguard::EVerdict_PassSlow)
    {
        LONG n = ::InterlockedIncrement(&g_lSlowAccepted);
        if (n <= 5)
        {
            char strA[96], strB[96];
            Log("accepted an entity with a vtable outside Engine/Game: vtable %s, slot %s (#%ld)",
                ModuleOf(uVtable, strA, sizeof(strA)), ModuleOf(uSlot, strB, sizeof(strB)), n);
        }
        return 1;
    }
    LONG n = ::InterlockedIncrement(&g_lRejected);
    if (n <= 50 || n % 100 == 0)
    {
        char strCaller[400];
        a_pfnDescribe(a_uContext, strCaller, sizeof(strCaller));
        if (bRead)
            Log("prevented a crash: deleted entity %08X (vtable %08X, slot %08X) passed to AttachTo %s (#%ld)",
                a_uEntity, uVtable, uSlot, strCaller, n);
        else
            Log("prevented a crash: unreadable entity %08X passed to AttachTo %s (#%ld)", a_uEntity, strCaller, n);
    }
    return 0;
}

DWORD __stdcall Check(DWORD a_uEntity, DWORD a_uReturn)
{
    return CheckEntity(a_uEntity, &DescribeReturn, a_uReturn);
}

DWORD __stdcall CheckInline(DWORD a_uEntity, DWORD a_uStack)
{
    return CheckEntity(a_uEntity, &DescribeStack, a_uStack);
}

// ---- Guard 3: inside Script.dll's Entity::AttachTo (all callers) ----

DWORD g_uAttachResume = 0;   // AttachTo+2D: test al, al
DWORD g_uAttachNullPath = 0; // AttachTo+1B7: the "no entity" exit (pop edi; mov al,1; pop ebp; ret 4)

// Entered by `jmp` from AttachTo+20 with ebp = eCEntity *, [esp] = saved edi, [esp+4] = saved ebp.
// ebx/esi/edi/ebp survive the stdcall; eax/ecx/edx are reloaded below or not used by AttachTo afterwards.
__declspec(naked) void Guard3()
{
    __asm {
        mov eax, esp
        push eax                    // stack snapshot for the log
        push ebp                    // eCEntity *
        call CheckInline
        test eax, eax
        jz reject
        mov eax, dword ptr [ebp]    // the original 13 bytes
        mov edx, dword ptr [eax+0A0h]
        mov ecx, ebp
        call edx
        jmp dword ptr [g_uAttachResume]
    reject:
        jmp dword ptr [g_uAttachNullPath]
    }
}

void InstallInlineGuard(HMODULE a_hScript)
{
    DWORD uEntry = reinterpret_cast<DWORD>(::GetProcAddress(a_hScript, ATTACH_TO_NAME));
    if (!uEntry)
    {
        Log("inline guard: Entity::AttachTo not exported by Script.dll - nothing changed there");
        return;
    }
    BYTE *pEntry = reinterpret_cast<BYTE *>(uEntry);
    if (!staleentityguard::MatchesAttachTo(pEntry))
    {
        Log("inline guard: Script.dll AttachTo (%08X) has unexpected code (other version or another mod patched it) "
            "- nothing changed there",
            uEntry);
        return;
    }
    DWORD uNullPath = staleentityguard::NullPathTarget(uEntry, pEntry);
    if (!g_Script.Contains(uNullPath))
    {
        Log("inline guard: null path %08X is outside Script.dll - nothing changed there", uNullPath);
        return;
    }
    g_uAttachResume = uEntry + staleentityguard::ATTACH_RESUME_OFFSET;
    g_uAttachNullPath = uNullPath;
    uint8_t arrPatch[staleentityguard::ATTACH_PATCH_SIZE];
    staleentityguard::BuildPatch(uEntry, reinterpret_cast<DWORD>(&Guard3), arrPatch);
    BYTE *p = pEntry + staleentityguard::ATTACH_PATCH_OFFSET;
    DWORD uOld = 0;
    if (!::VirtualProtect(p, sizeof(arrPatch), PAGE_EXECUTE_READWRITE, &uOld))
    {
        Log("inline guard: VirtualProtect failed (%lu) - nothing changed there", ::GetLastError());
        return;
    }
    // A plain copy is safe: ScriptInit runs on the main thread before any world is loaded, nobody is inside AttachTo.
    std::memcpy(p, arrPatch, sizeof(arrPatch));
    ::VirtualProtect(p, sizeof(arrPatch), uOld, &uOld);
    ::FlushInstructionCache(::GetCurrentProcess(), p, sizeof(arrPatch));
    char str[96];
    Log("inline guard: Script.dll Entity::AttachTo (%s) now checks every entity (focus, scripts of all mods)",
        ModuleOf(uEntry, str, sizeof(str)));
}

// Entity::AttachTo is __thiscall: ecx = Entity *this, [esp+4] = eCEntity *, ret 4.
__declspec(naked) void Guard()
{
    __asm {
        push ecx
        push dword ptr [esp+4]      // return address into Script_Game.dll (for the log)
        push dword ptr [esp+0Ch]    // eCEntity *
        call Check                  // stdcall, may change eax, ecx, edx
        pop ecx
        test eax, eax
        jnz pass
        mov dword ptr [esp+4], 0
    pass:
        jmp dword ptr [g_pfnAttachTo]
    }
}

// ---- Guard 2: CP potion regeneration -> gCAttribute::SetValue ----

DWORD const RVA_REGEN_CALL = 0x7BD1F;  // E8 rel32 -> Game+1838A0, preceded by `push eax` (50)
DWORD const RVA_SET_VALUE = 0x1838A0;  // ?SetValue@gCAttribute@@UAEXH@Z
DWORD const SET_VALUE_SLOT = 0x7C;     // Game+1838AC: mov eax,[edx+7Ch]; call eax
DWORD g_pfnSetValue = 0;
volatile LONG g_lRegenRejected = 0;

bool ReadSlot(DWORD a_uObject, DWORD a_uSlot, DWORD &a_uVtable, DWORD &a_uFunc)
{
    __try
    {
        a_uVtable = *reinterpret_cast<DWORD const volatile *>(a_uObject);
        if (a_uVtable < 0x10000)
            return false;
        a_uFunc = *reinterpret_cast<DWORD const volatile *>(a_uVtable + a_uSlot);
        return true;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return false;
    }
}

// 1 = call SetValue, 0 = skip. a_uSlotEntry = ebx = address of the regeneration slot (427D00h + n*18h).
DWORD __stdcall CheckAttribute(DWORD a_uAttribute, DWORD a_uSlotEntry)
{
    DWORD uVtable = 0, uFunc = 0;
    bool bRead = a_uAttribute >= 0x10000 && ReadSlot(a_uAttribute, SET_VALUE_SLOT, uVtable, uFunc);
    if (bRead && g_Game.Contains(uVtable) && g_Game.Contains(uFunc))
        return 1;
    LONG n = ::InterlockedIncrement(&g_lRegenRejected);
    if (n <= 50 || n % 100 == 0)
    {
        DWORD arrSlot[6] = {};
        __try
        {
            for (int i = 0; i < 6; ++i)
                arrSlot[i] = reinterpret_cast<DWORD const volatile *>(a_uSlotEntry)[i];
        }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
        }
        Log("prevented a crash: potion regeneration slot %08X (key %08X idx %u dur %u start %u left %u done %u) "
            "points to a non-attribute %08X (vtable %08X, slot7C %08X) - one tick skipped (#%ld)",
            a_uSlotEntry, arrSlot[0], arrSlot[1], arrSlot[2], arrSlot[3], arrSlot[4], arrSlot[5], a_uAttribute,
            uVtable, uFunc, n);
    }
    return 0;
}

// Replaces `call gCAttribute::SetValue` (__thiscall: ecx = attribute, [esp+4] = value, ret 4). ebx = slot entry.
__declspec(naked) void Guard2()
{
    __asm {
        push ecx
        push ebx
        push ecx
        call CheckAttribute         // stdcall, may change eax, ecx, edx (the caller is between pushad/popad)
        pop ecx
        test eax, eax
        jz skip
        jmp dword ptr [g_pfnSetValue]
    skip:
        ret 4
    }
}

void InstallRegenGuard()
{
    HMODULE hGame = ::GetModuleHandleA("Game.dll");
    if (!hGame)
        return;
    DWORD uBase = reinterpret_cast<DWORD>(hGame);
    if (!g_Game.uBegin)
        g_Game = ImageRange(hGame);
    BYTE *p = reinterpret_cast<BYTE *>(uBase + RVA_REGEN_CALL);
    DWORD uSetValue = reinterpret_cast<DWORD>(::GetProcAddress(hGame, "?SetValue@gCAttribute@@UAEXH@Z"));
    if (p[-1] != 0x50 || p[0] != 0xE8 || uSetValue != uBase + RVA_SET_VALUE ||
        *reinterpret_cast<DWORD *>(p + 1) != uSetValue - (uBase + RVA_REGEN_CALL + 5) || p[5] != 0x83 ||
        p[6] != 0xC3 || p[7] != 0x18)
    {
        Log("regen guard: Game.dll+7BD1F does not contain the expected CP code (other version or another mod) - "
            "nothing changed there");
        return;
    }
    g_pfnSetValue = uSetValue;
    DWORD uOld = 0;
    if (!::VirtualProtect(p, 5, PAGE_EXECUTE_READWRITE, &uOld))
    {
        Log("regen guard: VirtualProtect failed (%lu) - nothing changed there", ::GetLastError());
        return;
    }
    DWORD uRel = reinterpret_cast<DWORD>(&Guard2) - (uBase + RVA_REGEN_CALL + 5);
    std::memcpy(p + 1, &uRel, 4);
    ::VirtualProtect(p, 5, uOld, &uOld);
    ::FlushInstructionCache(::GetCurrentProcess(), p, 5);
    Log("regen guard: Game.dll+7BD1F (CP potion regeneration) now checks the attribute before SetValue");
}

// ---- Guard 4: projectile aiming at a deleted target (see StaleEntityGuardLogic.h) ----

DWORD g_uAimResume = 0;    // helper+48: mov ebx, [GetActor]
DWORD g_uAimNoVisual = 0;  // helper+157: aim at the target's world position
volatile LONG g_lAimRejected = 0;

// 1 = use the visual, 0 = take the "no visual" path. a_uTarget = ebx = the target eCEntity (for the log).
DWORD __stdcall CheckVisual(DWORD a_uPropertySet, DWORD a_uTarget)
{
    DWORD uVtable = 0, uFirst = 0;
    bool bRead = a_uPropertySet >= 0x10000 && a_uPropertySet != 0xFFFFFFFF &&
                 ReadSlot(a_uPropertySet, 0, uVtable, uFirst);
    staleentityguard::EVisual e =
        staleentityguard::JudgeVisual(a_uPropertySet, bRead, uVtable, uFirst, g_Engine, g_Game);
    if (e == staleentityguard::EVisual_Use)
        return 1;
    if (e == staleentityguard::EVisual_None)
        return 0;
    LONG n = ::InterlockedIncrement(&g_lAimRejected);
    if (n <= 50 || n % 100 == 0)
    {
        DWORD uTargetVt = 0, uDummy = 0;
        ReadSlot(a_uTarget, 0, uTargetVt, uDummy);
        Log("prevented a crash: projectile aimed at a deleted target %08X (vtable %08X), its visual %08X "
            "(vtable %08X) is garbage - aimed at the target position instead (#%ld)",
            a_uTarget, uTargetVt, a_uPropertySet, uVtable, n);
    }
    return 0;
}

// Entered by `jmp` from helper+40 with esi = visual property set, ebx = target entity.
// The code after both exits loads eax/ecx/edx itself; ebx/esi/edi/ebp survive the stdcall.
__declspec(naked) void Guard4()
{
    __asm {
        push ebx
        push esi
        call CheckVisual
        test eax, eax
        jz novisual
        jmp dword ptr [g_uAimResume]
    novisual:
        jmp dword ptr [g_uAimNoVisual]
    }
}

void InstallAimGuard()
{
    HMODULE hGame = ::GetModuleHandleA("Game.dll");
    DWORD uShoot = hGame ? reinterpret_cast<DWORD>(::GetProcAddress(hGame, "?Shoot@gCProjectile_PS@@QAEXXZ")) : 0;
    if (!uShoot)
    {
        Log("aim guard: gCProjectile_PS::Shoot not found in Game.dll - nothing changed there");
        return;
    }
    DWORD uCall = uShoot + staleentityguard::SHOOT_CALL_OFFSET;
    DWORD uHelper = staleentityguard::CallTarget(uCall, reinterpret_cast<uint8_t const *>(uCall));
    DWORD uSite = uHelper + staleentityguard::AIM_SITE_OFFSET;
    BYTE *p = reinterpret_cast<BYTE *>(uSite);
    if (!g_Game.Contains(uHelper) || !staleentityguard::MatchesAimSite(p))
    {
        Log("aim guard: Game.dll Shoot/aim code is not the expected one (other version or another mod) - "
            "nothing changed there");
        return;
    }
    DWORD uNoVisual = staleentityguard::AimNoVisualTarget(uSite, p);
    if (!g_Game.Contains(uNoVisual))
    {
        Log("aim guard: no-visual path %08X outside Game.dll - nothing changed there", uNoVisual);
        return;
    }
    g_uAimResume = uSite + staleentityguard::AIM_PATCH_SIZE;
    g_uAimNoVisual = uNoVisual;
    uint8_t arrPatch[staleentityguard::AIM_PATCH_SIZE];
    staleentityguard::BuildJmp(uSite, reinterpret_cast<DWORD>(&Guard4), arrPatch, sizeof(arrPatch));
    DWORD uOld = 0;
    if (!::VirtualProtect(p, sizeof(arrPatch), PAGE_EXECUTE_READWRITE, &uOld))
    {
        Log("aim guard: VirtualProtect failed (%lu) - nothing changed there", ::GetLastError());
        return;
    }
    std::memcpy(p, arrPatch, sizeof(arrPatch)); // main thread, before any world is loaded
    ::VirtualProtect(p, sizeof(arrPatch), uOld, &uOld);
    ::FlushInstructionCache(::GetCurrentProcess(), p, sizeof(arrPatch));
    char str[96];
    Log("aim guard: projectile aiming (%s) now checks the target's visual", ModuleOf(uSite, str, sizeof(str)));
}

// ---- Guard 5: eCEntityProxy::GetEntity returns NULL instead of a deleted entity (see StaleEntityGuardLogic.h) ----

DWORD g_uEngB = 0, g_uEngE = 0, g_uGameB = 0, g_uGameE = 0; // plain copies for the asm fast path
DWORD g_uProxyUse = 0, g_uProxyResolve = 0, g_uProxyNull = 0;
staleentityguard::SVtableCache g_ProxyCache;
volatile LONG g_lProxyRejected = 0;

// Slow path (vtable outside Engine/Game). 1 = return the entity, 0 = return NULL.
DWORD __stdcall CheckProxyEntity(DWORD a_uEntity, DWORD a_uReturn)
{
    DWORD uVtable = 0, uSlot = 0;
    bool bRead = ReadVtable(a_uEntity, uVtable, uSlot);
    if (bRead && g_ProxyCache.Has(uVtable))
        return 1;
    bool bVtableImage = bRead && IsImage(uVtable, false);
    bool bSlotCode = bRead && IsImage(uSlot, true);
    staleentityguard::EVerdict e =
        staleentityguard::Judge(bRead, uVtable, uSlot, g_Engine, g_Game, bVtableImage, bSlotCode);
    if (e != staleentityguard::EVerdict_Reject)
    {
        g_ProxyCache.Add(uVtable);
        char strA[96];
        Log("proxy guard: accepted an entity with a vtable outside Engine/Game: %s",
            ModuleOf(uVtable, strA, sizeof(strA)));
        return 1;
    }
    LONG n = ::InterlockedIncrement(&g_lProxyRejected);
    if (n <= 50 || n % 1000 == 0)
    {
        char strCaller[96];
        Log("prevented a crash: entity proxy still pointed to deleted entity %08X (vtable %08X, slot %08X) - "
            "GetEntity returned NULL to %s (#%ld)",
            a_uEntity, uVtable, uSlot, ModuleOf(a_uReturn, strCaller, sizeof(strCaller)), n);
    }
    return 0;
}

// Entered by `jmp` from GetEntity+11: edi = cached eCEntity *, esi = proxy, [esp] = saved edi, [esp+4] = saved esi,
// [esp+8] = return address. Live entities (vtable in Engine/Game) take the fast path: no call, no system call.
__declspec(naked) void Guard5()
{
    __asm {
        test edi, edi
        jz resolve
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

void InstallProxyGuard()
{
    HMODULE hEngine = ::GetModuleHandleA("Engine.dll");
    DWORD uEntry = hEngine ? reinterpret_cast<DWORD>(::GetProcAddress(
                                 hEngine, "?GetEntity@eCEntityProxy@@QAEPAVeCEntity@@XZ"))
                           : 0;
    DWORD uEntryConst = hEngine ? reinterpret_cast<DWORD>(::GetProcAddress(
                                      hEngine, "?GetEntity@eCEntityProxy@@QBEPBVeCEntity@@XZ"))
                                : 0;
    if (!g_Engine.uBegin || !g_Game.uBegin)
    {
        Log("proxy guard: Engine.dll/Game.dll ranges unknown - nothing changed there");
        return;
    }
    if (!uEntry || !staleentityguard::MatchesProxyGetEntity(reinterpret_cast<uint8_t const *>(uEntry)))
    {
        Log("proxy guard: Engine.dll eCEntityProxy::GetEntity is not the expected code - nothing changed there");
        return;
    }
    if (uEntryConst != uEntry)
        Log("proxy guard: note - const GetEntity is a separate function (%08X), only the non-const one is guarded",
            uEntryConst);
    g_uEngB = g_Engine.uBegin, g_uEngE = g_Engine.uEnd, g_uGameB = g_Game.uBegin, g_uGameE = g_Game.uEnd;
    g_uProxyUse = uEntry + staleentityguard::PROXY_USE_OFFSET;
    g_uProxyResolve = uEntry + staleentityguard::PROXY_RESOLVE_OFFSET;
    g_uProxyNull = uEntry + staleentityguard::PROXY_NULL_OFFSET;
    DWORD uSite = uEntry + staleentityguard::PROXY_PATCH_OFFSET;
    BYTE *p = reinterpret_cast<BYTE *>(uSite);
    uint8_t arrPatch[staleentityguard::PROXY_PATCH_SIZE];
    staleentityguard::BuildJmp(uSite, reinterpret_cast<DWORD>(&Guard5), arrPatch, sizeof(arrPatch));
    DWORD uOld = 0;
    if (!::VirtualProtect(p, sizeof(arrPatch), PAGE_EXECUTE_READWRITE, &uOld))
    {
        Log("proxy guard: VirtualProtect failed (%lu) - nothing changed there", ::GetLastError());
        return;
    }
    std::memcpy(p, arrPatch, sizeof(arrPatch)); // main thread, before any world is loaded
    ::VirtualProtect(p, sizeof(arrPatch), uOld, &uOld);
    ::FlushInstructionCache(::GetCurrentProcess(), p, sizeof(arrPatch));
    char str[96];
    Log("proxy guard: eCEntityProxy::GetEntity (%s) now returns NULL for deleted entities (focus, HUD, "
        "projectiles, scripts)",
        ModuleOf(uEntry, str, sizeof(str)));
}

// Finds the IAT slot of Script.dll's AttachTo in Script_Game.dll.
DWORD *FindImport(HMODULE a_hModule)
{
    BYTE *p = reinterpret_cast<BYTE *>(a_hModule);
    auto *pDos = reinterpret_cast<IMAGE_DOS_HEADER *>(p);
    auto *pNt = reinterpret_cast<IMAGE_NT_HEADERS32 *>(p + pDos->e_lfanew);
    IMAGE_DATA_DIRECTORY const &dir = pNt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    if (!dir.VirtualAddress)
        return nullptr;
    for (auto *pDesc = reinterpret_cast<IMAGE_IMPORT_DESCRIPTOR *>(p + dir.VirtualAddress); pDesc->Name; ++pDesc)
    {
        if (_stricmp(reinterpret_cast<char const *>(p + pDesc->Name), "Script.dll") != 0)
            continue;
        auto *pNames = reinterpret_cast<IMAGE_THUNK_DATA32 *>(
            p + (pDesc->OriginalFirstThunk ? pDesc->OriginalFirstThunk : pDesc->FirstThunk));
        auto *pSlots = reinterpret_cast<IMAGE_THUNK_DATA32 *>(p + pDesc->FirstThunk);
        for (; pNames->u1.AddressOfData; ++pNames, ++pSlots)
        {
            if (IMAGE_SNAP_BY_ORDINAL32(pNames->u1.Ordinal))
                continue;
            auto *pName = reinterpret_cast<IMAGE_IMPORT_BY_NAME *>(p + pNames->u1.AddressOfData);
            if (std::strcmp(reinterpret_cast<char const *>(pName->Name), ATTACH_TO_NAME) == 0)
                return reinterpret_cast<DWORD *>(&pSlots->u1.Function);
        }
    }
    return nullptr;
}

void Install()
{
    HMODULE hScriptGame = ::GetModuleHandleA("Script_Game.dll");
    if (!hScriptGame)
    {
        Log("Script_Game.dll is not loaded yet - loading it");
        hScriptGame = ::LoadLibraryA("Script_Game.dll");
    }
    HMODULE hScript = ::GetModuleHandleA("Script.dll");
    g_Engine = ImageRange(::GetModuleHandleA("Engine.dll"));
    g_Game = ImageRange(::GetModuleHandleA("Game.dll"));
    g_Script = ImageRange(hScript);
    HMODULE hSelf = nullptr;
    ::GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                         reinterpret_cast<LPCSTR>(&Guard3), &hSelf);
    g_Self = ImageRange(hSelf);
    if (hScript && g_Engine.uBegin && g_Game.uBegin)
        InstallInlineGuard(hScript);
    if (!hScriptGame || !hScript || !g_Engine.uBegin || !g_Game.uBegin)
    {
        Log("Script_Game.dll, Script.dll, Engine.dll or Game.dll not found - nothing changed");
        return;
    }
    g_uScriptGame = reinterpret_cast<DWORD>(hScriptGame);
    DWORD uReal = reinterpret_cast<DWORD>(::GetProcAddress(hScript, ATTACH_TO_NAME));
    DWORD *pSlot = FindImport(hScriptGame);
    if (!pSlot || !uReal)
    {
        Log("import of Entity::AttachTo not found in Script_Game.dll (other version?) - nothing changed");
        return;
    }
    char strA[96];
    if (*pSlot != uReal)
        Log("note: the import already pointed to %s, not to Script.dll's AttachTo - chaining to it",
            ModuleOf(*pSlot, strA, sizeof(strA)));
    g_pfnAttachTo = *pSlot;

    DWORD uOld = 0;
    if (!::VirtualProtect(pSlot, 4, PAGE_READWRITE, &uOld))
    {
        Log("VirtualProtect failed (%lu) - nothing changed", ::GetLastError());
        return;
    }
    ::InterlockedExchange(reinterpret_cast<LONG volatile *>(pSlot), reinterpret_cast<LONG>(&Guard));
    ::VirtualProtect(pSlot, 4, uOld, &uOld);
    Log("Script_Game.dll at %08X: Entity::AttachTo import (Script_Game+%05X) now checks entities "
        "(Engine %08X-%08X, Game %08X-%08X)",
        g_uScriptGame, reinterpret_cast<DWORD>(pSlot) - g_uScriptGame, g_Engine.uBegin, g_Engine.uEnd,
        g_Game.uBegin, g_Game.uEnd);
}

} // namespace

extern "C" __declspec(dllexport) gSScriptInit const *GE_STDCALL ScriptInit(void)
{
    g_pLog = std::fopen("StaleEntityGuard.log", "w");
    Log("Script_StaleEntityGuard 1.4.0 - stops crashes on deleted entities (entity proxies, focus, HUD, projectiles, GetCombatMoveLength and others) and in "
        "CP potion regeneration");
    HMODULE hSelf = nullptr;
    if (!::GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN,
                              reinterpret_cast<LPCSTR>(&ScriptInit), &hSelf))
        Log("pin FAILED (%lu) - nothing changed, to avoid a crash at exit", ::GetLastError());
    else
    {
        Install();
        InstallRegenGuard();
        InstallAimGuard();
        InstallProxyGuard();
    }
    static gSScriptInit s_ScriptInit;
    return &s_ScriptInit;
}

BOOL APIENTRY DllMain(HMODULE hModule, DWORD dwReason, LPVOID)
{
    // Nothing is written at DLL_PROCESS_DETACH: at process exit other threads are already gone and may have left
    // the CRT file lock taken. Every rejection is flushed to the log at once instead.
    if (dwReason == DLL_PROCESS_ATTACH)
        ::DisableThreadLibraryCalls(hModule);
    return TRUE;
}
