// Offline unit test for StaleEntityGuardLogic.h. Exit code = number of failed checks.
// Optional argument: path to the game's Script.dll - then the real AttachTo bytes are checked too.
// Scenario: ge3log37/40 (11.12.2026) - focus entity (dead ghost) with vtable 1008D194 (SharedBase), [vt+A0] = 0.

#include "../StaleEntityGuardLogic.h"
#include "../StaleEntityGuardProxyStub.h"

#include <cstdio>
#include <cstring>
#include <vector>

using namespace staleentityguard;

static int g_iFails = 0;
static int g_iChecks = 0;

static void Check(bool a_bOk, char const *a_strWhat)
{
    g_iChecks++;
    if (!a_bOk)
        g_iFails++;
    std::printf("[%s] %s\n", a_bOk ? "PASS" : "FAIL", a_strWhat);
}

// The real bytes of Script.dll (CP 1.75) at AttachTo = Script.dll+13E80.
static uint8_t const REAL[0x2F] = {0x55, 0x57, 0x68, 0xa8, 0x00, 0x00, 0x00, 0x8b, 0xf9, 0x6a, 0x00, 0x57,
                                   0xe8, 0xef, 0x3f, 0x01, 0x00, 0x8b, 0x6c, 0x24, 0x18, 0x83, 0xc4, 0x0c,
                                   0x85, 0xed, 0x0f, 0x84, 0x97, 0x01, 0x00, 0x00, 0x8b, 0x45, 0x00, 0x8b,
                                   0x90, 0xa0, 0x00, 0x00, 0x00, 0x8b, 0xcd, 0xff, 0xd2, 0x84, 0xc0};

// Minimal PE file reader (no Windows API): export lookup and bytes at an RVA.
struct SPeFile
{
    std::vector<uint8_t> d;
    uint32_t u32(size_t o) const { return o + 4 <= d.size() ? d[o] | d[o + 1] << 8 | d[o + 2] << 16 | uint32_t(d[o + 3]) << 24 : 0u; }
    uint32_t u16(size_t o) const { return o + 2 <= d.size() ? uint32_t(d[o] | d[o + 1] << 8) : 0u; }
    bool Load(char const *a_strPath)
    {
        FILE *f = std::fopen(a_strPath, "rb");
        if (!f)
            return false;
        uint8_t buf[65536];
        size_t n;
        while ((n = std::fread(buf, 1, sizeof(buf), f)) > 0)
            d.insert(d.end(), buf, buf + n);
        std::fclose(f);
        return d.size() > 0x40;
    }
    size_t ToOffset(uint32_t a_uRva) const
    {
        uint32_t nt = u32(0x3C), nSec = u16(nt + 6), sec = nt + 24 + u16(nt + 20);
        for (uint32_t i = 0; i < nSec; ++i)
        {
            size_t s = sec + i * 40;
            uint32_t va = u32(s + 12), vs = u32(s + 8), raw = u32(s + 20);
            if (a_uRva >= va && a_uRva < va + vs)
                return raw + (a_uRva - va);
        }
        return 0;
    }
    uint32_t ImageBase() const { return u32(u32(0x3C) + 24 + 28); }
    uint8_t const *At(uint32_t a_uRva, size_t a_uSize) const
    {
        size_t o = ToOffset(a_uRva);
        return o && o + a_uSize <= d.size() ? &d[o] : nullptr;
    }
    uint32_t Export(char const *a_strName) const
    {
        size_t e = ToOffset(u32(u32(0x3C) + 24 + 96));
        if (!e)
            return 0;
        size_t funcs = ToOffset(u32(e + 28)), names = ToOffset(u32(e + 32)), ords = ToOffset(u32(e + 36));
        for (uint32_t i = 0, n = u32(e + 24); i < n; ++i)
        {
            size_t nm = ToOffset(u32(names + i * 4));
            if (nm && std::strcmp(reinterpret_cast<char const *>(&d[nm]), a_strName) == 0)
                return u32(funcs + u16(ords + i * 2) * 4);
        }
        return 0;
    }
};

// --- Guard5 (StaleEntityGuardProxyStub.h) runs on fake entities ------------------------------------------------
// The stub is entered as from GetEntity+11 and leaves through one of three exits; stand-ins for the exits undo the
// fake GetEntity frame and return which exit was taken: 1 = use the entity, 0 = NULL (eax must be 0), 2 = resolve
// (ecx must be proxy+8), 9x = wrong registers.

static int g_iSlowCalls = 0;
static DWORD g_uSlowEntity = 0, g_uSlowReturn = 0, g_uSlowVerdict = 0;

DWORD __stdcall staleentityguard::CheckProxyEntity(DWORD a_uEntity, DWORD a_uReturn)
{
    ++g_iSlowCalls;
    g_uSlowEntity = a_uEntity;
    g_uSlowReturn = a_uReturn;
    return g_uSlowVerdict;
}

__declspec(naked) static void Guard5Finish()
{
    __asm {
        pop edi
        pop esi
        add esp, 4 // the fake return address
        pop ebx
        pop ebp
        ret
    }
}

__declspec(naked) static void UseExit()
{
    __asm {
        mov eax, 1
        jmp Guard5Finish
    }
}

__declspec(naked) static void NullExit()
{
    __asm {
        test eax, eax
        jnz bad
        mov eax, 0
        jmp Guard5Finish
    bad:
        mov eax, 90
        jmp Guard5Finish
    }
}

__declspec(naked) static void ResolveExit()
{
    __asm {
        lea edx, [esi+8]
        cmp ecx, edx
        jne bad
        mov eax, 2
        jmp Guard5Finish
    bad:
        mov eax, 92
        jmp Guard5Finish
    }
}

DWORD const FAKE_RETURN = 0x0DEADBEE;

// edi = a_uEntity, esi = a_uProxy, stack as at GetEntity+11 (saved edi, saved esi, return address).
__declspec(naked) static int __cdecl EnterGuard5(DWORD /*a_uEntity*/, DWORD /*a_uProxy*/)
{
    __asm {
        push ebp
        mov ebp, esp
        push ebx
        mov eax, [ebp+8]
        mov edx, [ebp+12]
        push FAKE_RETURN
        push esi
        push edi
        mov edi, eax
        mov esi, edx
        jmp staleentityguard::Guard5
    }
}

// -1 = the stub faulted (1.4.0 read [edi] for any non-NULL pointer)
static int RunGuard5(DWORD a_uEntity, DWORD a_uProxy)
{
    __try
    {
        return EnterGuard5(a_uEntity, a_uProxy);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return -1;
    }
}

static void TestGuard5()
{
    using namespace staleentityguard;
    g_uEngB = 0x10000000, g_uEngE = 0x10800000, g_uGameB = 0x20000000, g_uGameE = 0x20800000;
    g_uProxyUse = reinterpret_cast<DWORD>(&UseExit);
    g_uProxyNull = reinterpret_cast<DWORD>(&NullExit);
    g_uProxyResolve = reinterpret_cast<DWORD>(&ResolveExit);
    static DWORD s_arrEngine[2] = {0x10001234, 0}, s_arrGame[2] = {0x207FFFFC, 0}, s_arrForeign[2] = {0x30000000, 0},
                 s_arrEngEnd[2] = {0x10800000, 0}, s_arrProxy[4] = {};
    DWORD uProxy = reinterpret_cast<DWORD>(s_arrProxy);

    g_iSlowCalls = 0;
    Check(RunGuard5(0, uProxy) == 2 && g_iSlowCalls == 0, "guard5: no cached pointer -> resolve by GUID, ecx = proxy+8");
    Check(RunGuard5(reinterpret_cast<DWORD>(s_arrEngine), uProxy) == 1 && g_iSlowCalls == 0,
          "guard5: vtable in Engine -> fast path, no check");
    Check(RunGuard5(reinterpret_cast<DWORD>(s_arrGame), uProxy) == 1 && g_iSlowCalls == 0,
          "guard5: vtable in Game (last dword) -> fast path, no check");

    g_uSlowVerdict = 1;
    Check(RunGuard5(reinterpret_cast<DWORD>(s_arrForeign), uProxy) == 1 && g_iSlowCalls == 1 &&
              g_uSlowEntity == reinterpret_cast<DWORD>(s_arrForeign) && g_uSlowReturn == FAKE_RETURN,
          "guard5: foreign vtable -> checked (entity and caller passed), accepted -> used");
    Check(RunGuard5(reinterpret_cast<DWORD>(s_arrEngEnd), uProxy) == 1 && g_iSlowCalls == 2,
          "guard5: vtable = end of Engine -> not fast, checked");

    g_uSlowVerdict = 0;
    Check(RunGuard5(reinterpret_cast<DWORD>(s_arrForeign), uProxy) == 0 && g_iSlowCalls == 3,
          "guard5: foreign vtable rejected -> NULL (eax 0)");

    // 1.4.1: small garbage values are not read by the stub, the guarded check gets them
    g_iSlowCalls = 0;
    Check(RunGuard5(0x00001234, uProxy) == 0 && g_iSlowCalls == 1 && g_uSlowEntity == 0x1234,
          "guard5: pointer 00001234 -> guarded check, NULL, no fault in the stub");
    Check(RunGuard5(0x0000FFFF, uProxy) == 0 && g_iSlowCalls == 2, "guard5: pointer 0000FFFF -> guarded check");
    Check(RunGuard5(0x00000001, uProxy) == 0 && g_iSlowCalls == 3, "guard5: pointer 00000001 -> guarded check");
}

int main(int argc, char **argv)
{
    TestGuard5();

    // --- code recognition
    Check(MatchesAttachTo(REAL), "real CP 1.75 AttachTo bytes are recognised");
    uint8_t moved[0x2F];
    std::memcpy(moved, REAL, sizeof(moved));
    moved[0x0D] = 0x11, moved[0x1C] = 0x55; // other call/je distances (other build layout)
    Check(MatchesAttachTo(moved), "rel32 operands are wildcards");
    uint8_t patched[0x2F];
    std::memcpy(patched, REAL, sizeof(patched));
    patched[0x20] = 0xE9; // already patched (second load / another mod)
    Check(!MatchesAttachTo(patched), "already patched code is refused");
    uint8_t slot[0x2F];
    std::memcpy(slot, REAL, sizeof(slot));
    slot[0x25] = 0xA4;
    Check(!MatchesAttachTo(slot), "another vtable slot is refused");

    // --- addresses (Script.dll loaded at 3ADE0000 as in ge3log40)
    uint32_t const ENTRY = 0x3ADE0000 + 0x13E80;
    Check(NullPathTarget(ENTRY, REAL) == 0x3ADE0000 + 0x14037, "je target = Script.dll+14037 (pop edi; mov al,1)");
    Check(ENTRY + ATTACH_RESUME_OFFSET == 0x3ADE0000 + 0x13EAD, "resume = Script.dll+13EAD (the crash return address)");
    Check(ATTACH_PATCH_SIZE == 13, "patch covers exactly the 13 bytes of the virtual call");
    uint8_t arrPatch[ATTACH_PATCH_SIZE];
    BuildPatch(ENTRY, 0x5C6D1234, arrPatch);
    uint32_t uRel = arrPatch[1] | arrPatch[2] << 8 | arrPatch[3] << 16 | uint32_t(arrPatch[4]) << 24;
    Check(arrPatch[0] == 0xE9 && ENTRY + 0x20 + 5 + uRel == 0x5C6D1234, "jmp rel32 lands on the guard");
    bool bNops = true;
    for (uint32_t i = 5; i < ATTACH_PATCH_SIZE; ++i)
        bNops = bNops && arrPatch[i] == 0x90;
    Check(bNops, "rest of the patch is nop");
    BuildPatch(0x5C000000, 0x10000000, arrPatch); // guard below the patch: negative rel32
    uRel = arrPatch[1] | arrPatch[2] << 8 | arrPatch[3] << 16 | uint32_t(arrPatch[4]) << 24;
    Check(0x5C000000u + 0x20 + 5 + uRel == 0x10000000u, "backward jump wraps correctly");

    // --- verdicts (module ranges from ge3log40)
    SRange engine{0x01650000, 0x01CFE000}, game{0x011C0000, 0x01646000};
    Check(Judge(true, 0x01900000, 0x01700000, engine, game, false, false) == EVerdict_Pass, "live Engine entity passes");
    Check(Judge(true, 0x01500000, 0x01200000, engine, game, false, false) == EVerdict_Pass, "live Game entity passes");
    Check(Judge(true, 0x1008D194, 0x00000000, engine, game, true, false) == EVerdict_Reject,
          "ge3log40: vtable 1008D194 in SharedBase, slot 0 -> rejected");
    Check(Judge(true, 0x00050000, 0x0005000B, engine, game, false, false) == EVerdict_Reject,
          "ge3log39: garbage slot 0005000B -> rejected");
    Check(Judge(false, 0, 0, engine, game, false, false) == EVerdict_Reject, "unreadable memory -> rejected");
    Check(Judge(true, 0x5D100000, 0x5D101000, engine, game, true, true) == EVerdict_PassSlow,
          "entity class from a mod image passes (slow path)");
    Check(Judge(true, 0x5D100000, 0x20000000, engine, game, true, false) == EVerdict_Reject,
          "slot outside code -> rejected");

    // --- caller pick for the log
    SRange skip[2] = {{0x3ADE0000, 0x3AE52000}, {0x5C6D0000, 0x5C6F6000}};
    uint32_t stack[6] = {0x0019E898, 0x3ADF3C78, 0x3ADE55F0, 0x5C701234, 0x5C6D1000, 0x0123ABCD};
    bool code[6] = {false, true, true, true, true, true};
    uint32_t out[3] = {};
    size_t n = PickCallers(stack, code, 6, skip, 2, out, 3);
    Check(n == 2 && out[0] == 0x5C701234 && out[1] == 0x0123ABCD, "Script.dll/self skipped, mod caller first");
    n = PickCallers(stack, code, 6, skip, 2, out, 1);
    Check(n == 1, "at most a_uMax callers");

    // --- Guard 4 logic (Game.dll at 00C70000 as in ge3log41: helper = Game+151E30)
    uint32_t const GAME = 0x00C70000, SHOOT = GAME + 0x152210;
    uint8_t const CALL[5] = {0xE8, 0x41, 0xFB, 0xFF, 0xFF}; // Shoot+DA: call helper (rel = 151E30-1522EF)
    Check(CallTarget(SHOOT + SHOOT_CALL_OFFSET, CALL) == GAME + 0x151E30, "Shoot+DA calls the aim helper Game+151E30");
    Check(CallTarget(0x1000, REAL) == 0, "not a call -> 0");
    uint8_t const AIM[16] = {0x85, 0xf6, 0x0f, 0x84, 0x0f, 0x01, 0x00, 0x00, 0x8b, 0x1d, 0x2c, 0xcd, 0x24, 0x10, 0x8b, 0xce};
    uint32_t const SITE = GAME + 0x151E70;
    Check(MatchesAimSite(AIM), "real aim site bytes recognised");
    Check(AimNoVisualTarget(SITE, AIM) == GAME + 0x151F87, "no-visual path = helper+157 (Game+151F87)");
    uint8_t aim2[16];
    std::memcpy(aim2, AIM, 16);
    aim2[0] = 0xE9;
    Check(!MatchesAimSite(aim2), "patched aim site refused");
    uint8_t jmp[AIM_PATCH_SIZE];
    BuildJmp(SITE, 0x5C6D2000, jmp, AIM_PATCH_SIZE);
    uRel = jmp[1] | jmp[2] << 8 | jmp[3] << 16 | uint32_t(jmp[4]) << 24;
    Check(jmp[0] == 0xE9 && SITE + 5 + uRel == 0x5C6D2000 && jmp[5] == 0x90 && jmp[7] == 0x90,
          "aim jmp + 3 nops, resume at helper+48");
    Check(JudgeVisual(0, false, 0, 0, engine, game) == EVisual_None, "NULL visual -> engine's no-visual path, no log");
    Check(JudgeVisual(0xFFFFFFFF, false, 0, 0, engine, game) == EVisual_Bad, "ge3log41: visual FFFFFFFF -> bad");
    Check(JudgeVisual(0xDFAD5280, true, 0x01700000, 0x01200000, engine, game) == EVisual_Use, "live visual -> use");
    Check(JudgeVisual(0xDFAD5280, true, 0x1008D194, 0, engine, game) == EVisual_Bad, "reused memory -> bad");
    Check(JudgeVisual(0xDFAD5280, false, 0, 0, engine, game) == EVisual_Bad, "unreadable -> bad");

    // --- Guard 5 logic (Engine+5370)
    uint8_t const PROXY[0x3D] = {0x56, 0x8b, 0xf1, 0x8b, 0x46, 0x04, 0x85, 0xc0, 0x57, 0x74, 0x04, 0x8b, 0x38, 0xeb, 0x02, 0x33,
                                 0xff, 0x85, 0xff, 0x75, 0x23, 0x8d, 0x4e, 0x08, 0xff, 0x15, 0x70, 0x6f, 0x39, 0x10, 0x84, 0xc0,
                                 0x74, 0x16, 0x8b, 0x06, 0x8b, 0x10, 0x8b, 0xce, 0xff, 0xd2, 0x8b, 0xf8, 0x85, 0xff, 0x74, 0x0a,
                                 0x57, 0x8b, 0xce, 0xe8, 0x58, 0x91, 0x22, 0x00, 0x8b, 0xc7, 0x5f, 0x5e, 0xc3};
    Check(MatchesProxyGetEntity(PROXY), "real GetEntity bytes recognised");
    Check(PROXY[PROXY_USE_OFFSET] == 0x8B && PROXY[PROXY_USE_OFFSET + 1] == 0xC7, "use exit = mov eax, edi");
    Check(PROXY[PROXY_NULL_OFFSET] == 0x5F && PROXY[PROXY_NULL_OFFSET + 2] == 0xC3, "null exit = pop edi; pop esi; ret");
    Check(PROXY[PROXY_RESOLVE_OFFSET] == 0xFF && PROXY[PROXY_RESOLVE_OFFSET + 1] == 0x15, "resolve exit = call [IsValid]");
    Check(PROXY_PATCH_OFFSET + PROXY_PATCH_SIZE == PROXY_RESOLVE_OFFSET, "patch ends exactly at the resolve call");
    uint8_t proxy2[0x3D];
    std::memcpy(proxy2, PROXY, sizeof(proxy2));
    proxy2[0x11] = 0xE9;
    Check(!MatchesProxyGetEntity(proxy2), "already patched GetEntity refused");
    SVtableCache cache;
    Check(!cache.Has(0x5D100000) && !cache.Has(0), "empty cache");
    cache.Add(0x5D100000);
    Check(cache.Has(0x5D100000), "accepted vtable cached");
    for (uint32_t i = 1; i <= SVtableCache::SIZE; ++i)
        cache.Add(0x5E000000 + i);
    Check(!cache.Has(0x5D100000) && cache.Has(0x5E000000 + SVtableCache::SIZE), "cache is a ring");
    Check(Judge(true, 0x1008D194, 0, engine, game, true, false) == EVerdict_Reject,
          "ge3log42: proxy cell DFAD2810 with SharedBase vtable -> GetEntity returns NULL");

    // --- the installed game DLLs (argv[1] = Script.dll, argv[2] = Game.dll)
    if (argc > 1)
    {
        SPeFile pe;
        bool bLoad = pe.Load(argv[1]);
        uint32_t uRva = bLoad ? pe.Export("?AttachTo@Entity@@QAE_NPAVeCEntity@@@Z") : 0;
        uint8_t const *pCode = uRva ? pe.At(uRva, ATTACH_EXPECTED_SIZE) : nullptr;
        Check(pCode != nullptr, "Script.dll: AttachTo export found");
        if (pCode)
        {
            Check(MatchesAttachTo(pCode), "Script.dll: AttachTo code matches -> guard 3 will install");
            Check(NullPathTarget(pe.ImageBase() + uRva, pCode) == pe.ImageBase() + 0x14037, "Script.dll: null path = +14037");
        }
    }
    if (argc > 2)
    {
        SPeFile pe;
        bool bLoad = pe.Load(argv[2]);
        uint32_t uShoot = bLoad ? pe.Export("?Shoot@gCProjectile_PS@@QAEXXZ") : 0;
        uint8_t const *pCall = uShoot ? pe.At(uShoot + SHOOT_CALL_OFFSET, 5) : nullptr;
        Check(pCall != nullptr, "Game.dll: gCProjectile_PS::Shoot export found");
        if (pCall)
        {
            uint32_t uBase = pe.ImageBase();
            uint32_t uHelper = CallTarget(uBase + uShoot + SHOOT_CALL_OFFSET, pCall);
            uint8_t const *pSite = uHelper ? pe.At(uHelper - uBase + AIM_SITE_OFFSET, AIM_EXPECTED_SIZE) : nullptr;
            Check(uHelper - uBase == 0x151E30, "Game.dll: Shoot calls helper +151E30");
            Check(pSite && MatchesAimSite(pSite), "Game.dll: aim site matches -> guard 4 will install");
            Check(pSite && AimNoVisualTarget(uHelper + AIM_SITE_OFFSET, pSite) - uBase == 0x151F87,
                  "Game.dll: no-visual path = +151F87");
        }
    }

    if (argc > 3)
    {
        SPeFile pe;
        bool bLoad = pe.Load(argv[3]);
        uint32_t u1 = bLoad ? pe.Export("?GetEntity@eCEntityProxy@@QAEPAVeCEntity@@XZ") : 0;
        uint32_t u2 = bLoad ? pe.Export("?GetEntity@eCEntityProxy@@QBEPBVeCEntity@@XZ") : 0;
        uint8_t const *pCode = u1 ? pe.At(u1, PROXY_EXPECTED_SIZE) : nullptr;
        Check(pCode && MatchesProxyGetEntity(pCode), "Engine.dll: GetEntity matches -> guard 5 will install");
        Check(u1 && u1 == u2, "Engine.dll: const and non-const GetEntity are one function (one patch covers both)");
    }

    std::printf("%d checks, %d FAIL\n", g_iChecks, g_iFails);
    return g_iFails;
}
