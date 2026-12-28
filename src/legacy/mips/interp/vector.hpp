// What the files of the PSP's vector unit share (vfpu.cpp, vfpu_vector.cpp, vfpu_matrix.cpp): the fields of an instruction, and reading and writing registers whose numbers are only known now. What each instruction does
// with its lanes and with the prefixes is written in ops/vfpu.hpp.
//
// Prefixes always wait in the control registers here: vpfxs, vpfxt and vpfxd put them there, and the instruction that uses them takes them out. The recompiler, which folds most of them, ends with the same registers.
#pragma once

#include "frame.hpp"
#include "nue_legacy/mips/ops/vfpu.hpp"

namespace nue::legacy::mips::interp::unit {

using namespace ops::vfpu;

struct Fields {
    unsigned d, s, t, n;                                                                          // the registers vd, vs, vt, and the size: 1 single, 2 pair, 3 triple, 4 quad
    explicit Fields(Word w) : d(w.bits & 127), s(w.bits >> 8 & 127), t(w.bits >> 16 & 127), n(1 + (w.bits >> 7 & 1) + (w.bits >> 14 & 2)) {}
};
// The sizes that an instruction has, as bits: 1 << n for n lanes. Others are no instructions.
enum Sizes : uint8_t { kSingle = 2, kPair = 4, kTriple = 8, kQuad = 16, kAll = 30, kMany = 28, kSmall = 6, kEven = 20 };
constexpr bool has(uint8_t sizes, unsigned n) { return (sizes >> n & 1) != 0; }

}  // namespace nue::legacy::mips::interp::unit
