// One instruction as text -> its word: the inverse of text() in isa/isa.hpp, over the same table. For tests, which can then say what they run in the words that the
// recompiler uses in its comments and messages.
//
//   uint32_t word;
//   std::string error;
//   if (!assemble("psq_l f1, -8(r4), 1, 5", 0x80003100, word, &error)) std::puts(error.c_str());
//
// It takes what text() writes and nothing else: the mnemonics of ops.inc with `o`, `l`, `a` and `.` behind them, registers as rN, fN, vN and crN, bits of the
// condition register, special registers and all other fields as numbers (decimal, or hexadecimal with 0x), a displacement as `offset(rA)`, the target of b and bc as
// an address, and `.long 0x...`. There are no simplified mnemonics (li, mr, blr), no labels, no expressions.
#pragma once
#include "isa/isa.hpp"

#include <string_view>

namespace nue::legacy::ppc::tool {

// `address` is where the instruction will lie: a branch holds a distance. false: `error` says what is wrong, and `word` is as it was.
bool assemble(std::string_view line, uint32_t address, uint32_t& word, std::string* error = nullptr);

}  // namespace nue::legacy::ppc::tool
