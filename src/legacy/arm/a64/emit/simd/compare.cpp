// Comparisons of whole numbers, whose result is a mask, and what is done with masks: the operations on bits.
#include "a64/emit/simd/simd.hpp"

namespace nue::legacy::arm::tool::a64::simd {

bool emit_bits(Writer& w, const Insn& i) {
    using enum A64Op;
    using enum Operands;
    static constexpr Lanes kTable[] = {
        {CMEQ_reg_1, CMEQ_reg_2, "cmeq", false, NM, kAll, k64},     {CMGT_reg_1, CMGT_reg_2, "cmgt", true, NM, kAll, k64},      {CMGE_reg_1, CMGE_reg_2, "cmge", true, NM, kAll, k64},
        {CMHI_1, CMHI_2, "cmgt", false, NM, kAll, k64},             {CMHS_1, CMHS_2, "cmge", false, NM, kAll, k64},             {CMTST_1, CMTST_2, "cmtst", false, NM, kAll, k64},
        {CMEQ_zero_1, CMEQ_zero_2, "cmeq", false, NZero, kAll, k64}, {CMGT_zero_1, CMGT_zero_2, "cmgt", true, NZero, kAll, k64}, {CMGE_zero_1, CMGE_zero_2, "cmge", true, NZero, kAll, k64},
        {CMLT_1, CMLT_2, "cmgt", true, ZeroN, kAll, k64},           {CMLE_1, CMLE_2, "cmge", true, ZeroN, kAll, k64},
    };
    if (emit_lanes(w, i, kTable)) return true;

    const uint32_t d = rd(i), n = rn(i), m = rm(i);
    // Bits do not care for lanes, so nothing in the functions knows how long the operands are.
    const auto put = [&](const std::string& value) { w.line("c.v[{}] = {}{}{};", d, full(i) ? "" : "a64_low(", value, full(i) ? "" : ")"); };
    switch (i.op()) {
        case AND_asimd: put(fmt::format("a64_and(c.v[{}], c.v[{}])", n, m)); return true;
        case BIC_asimd_reg: put(fmt::format("a64_bic(c.v[{}], c.v[{}])", n, m)); return true;
        case ORR_asimd_reg: put(n == m ? v(n) : fmt::format("a64_orr(c.v[{}], c.v[{}])", n, m)); return true;        // mov
        case ORN_asimd: put(fmt::format("a64_orn(c.v[{}], c.v[{}])", n, m)); return true;
        case EOR_asimd: put(fmt::format("a64_eor(c.v[{}], c.v[{}])", n, m)); return true;
        case NOT: put(fmt::format("a64_not(c.v[{}])", n)); return true;
        case BSL: put(fmt::format("a64_bsl(c.v[{}], c.v[{}], c.v[{}])", d, n, m)); return true;        // the mask is in d, or in m for the other two, which keep what is in d
        case BIT: put(fmt::format("a64_bsl(c.v[{}], c.v[{}], c.v[{}])", m, n, d)); return true;
        case BIF: put(fmt::format("a64_bsl(c.v[{}], c.v[{}], c.v[{}])", m, d, n)); return true;
        default: return false;
    }
}

}  // namespace nue::legacy::arm::tool::a64::simd
