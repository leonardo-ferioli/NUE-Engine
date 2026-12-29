// Floating point in lanes, and the scalar forms that only Advanced SIMD has. A scalar goes through the same functions as float.cpp's instructions do, beside which
// a64_fmulx_s and its like stand; a comparison gives a mask, so its scalar form is one lane.
#include "a64/emit/simd/simd.hpp"

namespace nue::legacy::arm::tool::a64::simd {

bool emit_numbers(Writer& w, const Insn& i) {
    using enum A64Op;
    enum class Way : uint8_t { Two, Into, One, Bits, Mask, MaskZero, ZeroMask, Pair };
    struct Row { Key scalar, vector; const char* name; Way way; };
    using enum Way;
    static constexpr Row kTable[] = {
        {{}, FADD_2, "fadd", Two},                      {{}, FSUB_2, "fsub", Two},                      {{}, FMUL_vec_2, "fmul", Two},              {{}, FDIV_2, "fdiv", Two},
        {{}, FMAX_2, "fmax", Two},                      {{}, FMIN_2, "fmin", Two},                      {{}, FMAXNM_2, "fmaxnm", Two},              {{}, FMINNM_2, "fminnm", Two},
        {FMULX_vec_2, FMULX_vec_4, "fmulx", Two},       {FABD_2, FABD_4, "fabd", Two},                  {FRECPS_2, FRECPS_4, "frecps", Two},        {FRSQRTS_2, FRSQRTS_4, "frsqrts", Two},
        {{}, FMLA_vec_2, "fmla", Into},                 {{}, FMLS_vec_2, "fmls", Into},                 {{}, FSQRT_2, "fsqrt", One},
        {FRECPE_2, FRECPE_4, "frecpe", One},            {FRSQRTE_2, FRSQRTE_4, "frsqrte", One},         {FRECPX_2, {}, "frecpx", One},
        {{}, FABS_2, "fabs", Bits},                     {{}, FNEG_2, "fneg", Bits},
        {FADDP_pair_2, FADDP_vec_2, "faddp", Pair},     {FMAXP_pair_2, FMAXP_vec_2, "fmaxp", Pair},     {FMINP_pair_2, FMINP_vec_2, "fminp", Pair},
        {FMAXNMP_pair_2, FMAXNMP_vec_2, "fmaxnmp", Pair}, {FMINNMP_pair_2, FMINNMP_vec_2, "fminnmp", Pair},
        {FCMEQ_reg_2, FCMEQ_reg_4, "fcmeq", Mask},      {FCMGE_reg_2, FCMGE_reg_4, "fcmge", Mask},      {FCMGT_reg_2, FCMGT_reg_4, "fcmgt", Mask},
        {FACGE_2, FACGE_4, "facge", Mask},              {FACGT_2, FACGT_4, "facgt", Mask},
        {FCMEQ_zero_2, FCMEQ_zero_4, "fcmeq", MaskZero}, {FCMGE_zero_2, FCMGE_zero_4, "fcmge", MaskZero}, {FCMGT_zero_2, FCMGT_zero_4, "fcmgt", MaskZero},
        {FCMLE_2, FCMLE_4, "fcmge", ZeroMask},          {FCMLT_2, FCMLT_4, "fcmgt", ZeroMask},
    };
    const Row* row = nullptr;
    for (const Row& r : kTable) if ((one_lane(i) ? r.scalar : r.vector).is(i)) { row = &r; break; }
    if (!row) return false;

    const bool wide = i.bits(22, 22), scalar = one_lane(i);
    if (wide && !scalar && !full(i)) return w.refuse(i, kNoPair), true;
    const std::string d = v(rd(i)), n = v(rn(i)), m = v(rm(i)), shaped = number_shape(i, wide);
    const char s = wide ? 'd' : 's';
    const auto one = [&](const std::string& r) { return fmt::format("a64_{}({})", s, r); };
    const auto lane = [&](uint32_t k) { return fmt::format("a64_lane<{}>({}, {})", wide ? "double" : "float", n, k); };
    switch (row->way) {
        case Two:
            if (scalar) w.line("{} = a64_v(a64_{}_{}(c, {}, {}));", d, row->name, s, one(n), one(m));
            else w.line("{} = a64_{}{}(c, {}, {});", d, row->name, shaped, n, m);
            break;
        case One:
            if (scalar) w.line("{} = a64_v(a64_{}_{}(c, {}));", d, row->name, s, one(n));
            else w.line("{} = a64_{}{}(c, {});", d, row->name, shaped, n);
            break;
        case Pair:                                                                               // the scalar form: the two lanes of n, by the function without the p
            if (scalar) w.line("{} = a64_v(a64_{}_{}(c, {}, {}));", d, std::string_view(row->name).substr(0, std::string_view(row->name).size() - 1), s, lane(0), lane(1));
            else w.line("{} = a64_{}{}(c, {}, {});", d, row->name, shaped, n, m);
            break;
        case Into: w.line("{0} = a64_{1}{2}(c, {0}, {3}, {4});", d, row->name, shaped, n, m); break;
        case Bits: w.line("{} = a64_{}{}({});", d, row->name, shaped, n); break;
        case Mask: w.line("{} = a64_{}{}(c, {}, {});", d, row->name, shaped, n, m); break;
        case MaskZero: w.line("{} = a64_{}{}(c, {}, 0);", d, row->name, shaped, n); break;
        case ZeroMask: w.line("{} = a64_{}{}(c, 0, {});", d, row->name, shaped, n); break;
    }
    return true;
}

}  // namespace nue::legacy::arm::tool::a64::simd
