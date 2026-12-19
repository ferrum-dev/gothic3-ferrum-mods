// AlwaysStealLogic.h - pure logic of AlwaysSteal (no engine, no Windows): signature search and patch decision.
// Community Patch Script_Game.dll, pickpocket: success if rand(0..99) <= 85 + Thief/2 - min(NPC level, 50).
//   cmp eax,esi ; mov esi,[abs] ; jle <fail>   -> the jle (7E) becomes jmp (EB), so the "fail" check never fires.
#pragma once

#include <cstddef>
#include <cstdint>

namespace alwayssteal
{

// 3B C6 | 8B 35 xx xx xx xx | 7E 52
static uint8_t const SIG[] = {0x3B, 0xC6, 0x8B, 0x35, 0, 0, 0, 0, 0x7E, 0x52};
static bool const SIG_FIXED[] = {true, true, true, true, false, false, false, false, true, true};
static size_t const SIG_LEN = sizeof(SIG);
static size_t const SIG_JUMP = 8; // offset of the jle/jmp opcode inside the signature
static uint8_t const OP_JLE = 0x7E;
static uint8_t const OP_JMP = 0xEB;

enum class State
{
    Original, // jle - pickpocket chance as in the game
    Patched,  // jmp - already 100%
};

// True if the signature matches at p (the jump byte may be the original or the patched one).
inline bool MatchAt(uint8_t const *p, State &a_state)
{
    for (size_t i = 0; i < SIG_LEN; i++)
    {
        if (!SIG_FIXED[i])
            continue;
        if (i == SIG_JUMP)
        {
            if (p[i] != OP_JLE && p[i] != OP_JMP)
                return false;
            continue;
        }
        if (p[i] != SIG[i])
            return false;
    }
    a_state = p[SIG_JUMP] == OP_JMP ? State::Patched : State::Original;
    return true;
}

// Counts matches in [p, p+len); the position of the jump byte of the last one goes to a_pJump.
inline size_t Find(uint8_t const *p, size_t len, uint8_t const *&a_pJump, State &a_state)
{
    size_t n = 0;
    if (len < SIG_LEN)
        return 0;
    for (size_t i = 0; i + SIG_LEN <= len; i++)
    {
        State s;
        if (MatchAt(p + i, s))
        {
            n++;
            a_pJump = p + i + SIG_JUMP;
            a_state = s;
        }
    }
    return n;
}

// Patch only if there is exactly one match and it is not patched yet.
enum class Decision
{
    Patch,
    AlreadyPatched,
    NotFound,
    Ambiguous,
};

inline Decision Decide(size_t a_nMatches, State a_state)
{
    if (a_nMatches == 0)
        return Decision::NotFound;
    if (a_nMatches > 1)
        return Decision::Ambiguous;
    return a_state == State::Patched ? Decision::AlreadyPatched : Decision::Patch;
}

} // namespace alwayssteal
