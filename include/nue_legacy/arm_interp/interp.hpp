// An interpreter for 32-bit ARM code on the context of the recompiled code: what no translation covers. Code that a game decompresses, builds or changes in memory, and
// functions that the analysis missed. It calls recompiled functions when it reaches one and stops when the guest is back.
//
//   host.miss = &arm::a32_interpret_miss<arm::Isa::V4T>;                   // instead of a stop; each key is logged once
#pragma once
#include "nue_legacy/arm/a32/run.hpp"

namespace nue::legacy::arm {

struct A32InterpResult { uint64_t instructions = 0; };

// From `key` until the guest goes to a function of the context's A32Code by a jump or a call, or to an address that a call below waits for: rule 2 of context.h. Memory,
// system calls, coprocessors, polls (one instruction, one unit of the budget) and the rest go through the context as for recompiled code. `base` as there.
A32InterpResult a32_interpret(A32Context& c, uint8_t* base, uint32_t key, Isa isa);

template <Isa isa> void a32_interpret_miss(A32Context& c, uint8_t* base, uint32_t key) { a32_interpret(c, base, key, isa); }

// The keys that were interpreted since the start, for the option `entries_file` of the recompiler. One line each: hexadecimal, bit 0 the state.
void a32_write_misses(const char* path);

}  // namespace nue::legacy::arm
