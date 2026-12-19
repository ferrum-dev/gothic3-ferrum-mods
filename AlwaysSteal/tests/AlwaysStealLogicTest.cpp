// Offline unit test for AlwaysStealLogic.h. Exit code = number of failed checks.
// Optional argument: path to the game's Script_Game.dll - then the real pickpocket check is searched too.
#include "AlwaysStealLogic.h"

#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <vector>

using namespace alwayssteal;

static int g_iFails = 0, g_iChecks = 0;
static void Check(bool ok, char const *what)
{
    g_iChecks++;
    if (!ok)
        g_iFails++;
    std::printf("[%s] %s\n", ok ? "PASS" : "FAIL", what);
}

// Real bytes from Script_Game.dll (CP 1.75), file offset 0x3DF30..: cmp eax,esi; mov esi,[1000E4270]; jle +52
static uint8_t const REAL[] = {0x3B, 0xC6, 0x8B, 0x35, 0x70, 0x42, 0x0E, 0x10, 0x7E, 0x52, 0x8D, 0x44};

int main(int argc, char **argv)
{
    uint8_t const *pJ = nullptr;
    State st = State::Original;

    Check(Find(REAL, sizeof(REAL), pJ, st) == 1 && st == State::Original && pJ == REAL + 8, "real bytes: 1 match, original, jump at +8");
    Check(Decide(1, State::Original) == Decision::Patch, "decide: one original match -> patch");
    Check(Decide(1, State::Patched) == Decision::AlreadyPatched, "decide: patched -> nothing to do");
    Check(Decide(0, State::Original) == Decision::NotFound, "decide: no match -> not found");
    Check(Decide(2, State::Original) == Decision::Ambiguous, "decide: two matches -> refuse");

    std::vector<uint8_t> v(REAL, REAL + sizeof(REAL));
    v[8] = OP_JMP;
    Check(Find(v.data(), v.size(), pJ, st) == 1 && st == State::Patched, "patched bytes: 1 match, patched");

    v.assign(REAL, REAL + sizeof(REAL));
    v[0x4] = 0x11; v[0x5] = 0x22; v[0x6] = 0x33; v[0x7] = 0x44; // address bytes are wildcards
    Check(Find(v.data(), v.size(), pJ, st) == 1, "address bytes do not matter");

    for (size_t i : {0u, 1u, 2u, 3u, 9u})
    {
        v.assign(REAL, REAL + sizeof(REAL));
        v[i] ^= 0xFF;
        char buf[64];
        std::snprintf(buf, sizeof(buf), "changed fixed byte %u: no match", static_cast<unsigned>(i));
        Check(Find(v.data(), v.size(), pJ, st) == 0, buf);
    }
    v.assign(REAL, REAL + sizeof(REAL));
    v[8] = 0x75; // jne - not our jump
    Check(Find(v.data(), v.size(), pJ, st) == 0, "another jump opcode: no match");

    Check(Find(REAL, SIG_LEN - 1, pJ, st) == 0, "buffer shorter than the signature: no match");
    Check(Find(REAL, 0, pJ, st) == 0, "empty buffer: no match");

    v.assign(REAL, REAL + 10);
    v.insert(v.end(), REAL, REAL + 10);
    Check(Find(v.data(), v.size(), pJ, st) == 2 && Decide(2, st) == Decision::Ambiguous, "two sites: ambiguous");

    // jump byte is the only byte the patch changes
    v.assign(REAL, REAL + sizeof(REAL));
    std::vector<uint8_t> w = v;
    w[SIG_JUMP] = OP_JMP;
    int diff = 0;
    for (size_t i = 0; i < v.size(); i++)
        diff += v[i] != w[i];
    Check(diff == 1, "patch changes exactly one byte");

    if (argc > 1)
    {
        std::ifstream f(argv[1], std::ios::binary);
        std::vector<uint8_t> d((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
        Check(d.size() > 1000000, "Script_Game.dll read");
        size_t n = Find(d.data(), d.size(), pJ, st);
        Check(n == 1, "Script_Game.dll: exactly one pickpocket check");
        Check(n == 1 && static_cast<size_t>(pJ - d.data()) == 0x3DF38, "Script_Game.dll: jump at file offset 0x3DF38");
        Check(n == 1 && (st == State::Original || st == State::Patched), "Script_Game.dll: jle or jmp");
    }
    std::printf("AlwaysSteal: %d проверок, %d FAIL\n", g_iChecks, g_iFails);
    return g_iFails;
}
