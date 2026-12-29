// Rows of the table that are Advanced SIMD of later processors. The table is one for all of them; code for the Cortex-A57 has none of these, so a word that looks like one
// is data, or a program for another machine.
#include "a64/emit/simd/simd.hpp"

#include <algorithm>

namespace nue::legacy::arm::tool::a64::simd {

bool emit_absent(Writer& w, const Insn& i) {
    using enum A64Op;
    static constexpr A64Op kHalves[] = {
        FCMEQ_reg_1, FRECPS_1, FRSQRTS_1, FCMEQ_zero_1, FRECPE_1, FRECPX_1, FRSQRTE_1, FMLA_elt_1, FMLS_elt_1, FCMEQ_reg_3, FRECPS_3, FRSQRTS_3, FMLA_vec_1, FMLS_vec_1, FRINTN_1,
        FRINTM_1, FCMEQ_zero_3, FABS_1, FRINTP_1, FRINTZ_1, FRECPE_3, FRINTA_1, FRINTX_1, FNEG_1, FRINTI_1, FRSQRTE_3, FMOV_3, FMLA_elt_3, FMLS_elt_3,
    };
    static constexpr A64Op kNewer[] = {
        SDOT_vec, UDOT_vec, FCMLA_vec, FCADD_vec, SDOT_elt, UDOT_elt, FCMLA_elt, SM3TT1A, SM3TT1B, SM3TT2A, SM3TT2B, SM3PARTW1, SM3PARTW2, SM3SS1, SM4E, SM4EKEY,
        SHA512H, SHA512H2, SHA512SU0, SHA512SU1, RAX1, XAR, EOR3, BCAX,
    };
    const auto in = [&](std::span<const A64Op> list) { return std::find(list.begin(), list.end(), i.op()) != list.end(); };
    if (in(kHalves)) w.refuse(i, kNoHalves);
    else if (in(kNewer)) w.refuse(i, kLater);
    else return false;
    return true;
}

}  // namespace nue::legacy::arm::tool::a64::simd
