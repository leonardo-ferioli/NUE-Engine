// tbl and tbx: bytes of one to four registers in a row, by their number.
#include "a64/emit/simd/simd.hpp"

namespace nue::legacy::arm::tool::a64::simd {

bool emit_tables(Writer& w, const Insn& i) {
    const bool keeps = i.is(A64Op::TBX);
    if (!keeps && !i.is(A64Op::TBL)) return false;
    std::string operands = keeps ? v(rd(i)) + ", " : "";
    operands += v(rm(i));
    for (uint32_t k = 0; k <= i.bits(14, 13); ++k) operands += ", " + v(rn(i) + k);              // v0 comes after v31
    w.line("c.v[{}] = a64_{}<{}>({});", rd(i), keeps ? "tbx" : "tbl", full(i) ? 16 : 8, operands);
    return true;
}

}  // namespace nue::legacy::arm::tool::a64::simd
