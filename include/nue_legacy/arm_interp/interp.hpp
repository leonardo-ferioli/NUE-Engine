// An interpreter for 32-bit ARM code on the context of the recompiled code: what no translation covers. Code that a game decompresses, builds or changes in memory, and
// functions that the analysis missed. It calls recompiled functions when it reaches one and stops when the guest is back.
//
//   host.miss = &arm::a32_interpret_miss<arm::Isa::V4T>;                   // instead of a stop; each key is logged once
//
// src/legacy/arm_interp/README.md: what it runs, how it shares the host's stack with recompiled code, and how its log goes back to the recompiler.
#pragma once
#include "nue_legacy/arm/a32/run.hpp"

#include <array>

namespace nue::legacy::arm {

struct A32InterpResult { uint64_t instructions = 0; };

// What instructions cost, for a console whose budget counts cycles: the names and the meaning of the recompiler's option [cycles] (src/legacy/arm/a32/emit/README.md, "Time"), so
// that the same function takes as long either way. The arrays go by the top byte of an address: the instruction's own, or the one that it loads from or stores to.
struct A32InterpCosts {
    std::array<uint8_t, 256> arm_s, arm_n, thumb_s, thumb_n;    // the fetch of an instruction, in sequence and not. arm_s and thumb_s: 1 or more
    std::array<uint8_t, 256> word_s, word_n, half_n;            // a word of data: the further ones of a block, the first one; a byte or a halfword
    uint8_t internal = 1, multiply = 2, coprocessor = 1;
    constexpr A32InterpCosts() { for (std::array<uint8_t, 256>* const row : {&arm_s, &arm_n, &thumb_s, &thumb_n, &word_s, &word_n, &half_n}) row->fill(1); }
};

// From `key` until the guest goes to a function of the context's A32Code by a jump or a call, or to an address that a call below waits for: rule 2 of context.h. Memory,
// system calls, coprocessors, polls (one instruction, one unit of the budget) and the rest go through the context as for recompiled code. `base` as there.
//
// A function that it calls is run and comes back here: only a jump ends it. It ends as well when the calls below it are over, because the guest threw their frames away; whoever called
// it finds out with a32_back or a32_run, as after any function. `costs`: another measure for the budget; it stays where it is while the guest runs.
A32InterpResult a32_interpret(A32Context& c, uint8_t* base, uint32_t key, Isa isa, const A32InterpCosts* costs = nullptr);

template <Isa isa, const A32InterpCosts* costs = nullptr> void a32_interpret_miss(A32Context& c, uint8_t* base, uint32_t key) { a32_interpret(c, base, key, isa, costs); }

// The keys that were interpreted since the start, for the option `entries_file` of the recompiler. One line each: hexadecimal, bit 0 the state. What stands behind the number is for
// the reader.
void a32_write_misses(const char* path);

}  // namespace nue::legacy::arm
