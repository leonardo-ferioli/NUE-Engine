// Everything that stops at the largest and the smallest number of its type and then sets QC.
#include "a64/emit/simd/simd.hpp"

namespace nue::legacy::arm::tool::a64::simd {

bool emit_saturating(Writer& w, const Insn& i) {
    using enum A64Op;
    using enum Operands;
    static constexpr uint8_t kMiddle = k16 | k32;
    static constexpr Lanes kTable[] = {
        {SQADD_1, SQADD_2, "qadd", true, NM, kAll, kAll, true},                 {UQADD_1, UQADD_2, "qadd", false, NM, kAll, kAll, true},
        {SQSUB_1, SQSUB_2, "qsub", true, NM, kAll, kAll, true},                 {UQSUB_1, UQSUB_2, "qsub", false, NM, kAll, kAll, true},
        {SUQADD_1, SUQADD_2, "qadd_other", true, DN, kAll, kAll, true},         {USQADD_1, USQADD_2, "qadd_other", false, DN, kAll, kAll, true},
        {SQABS_1, SQABS_2, "qabs", true, N, kAll, kAll, true},                  {SQNEG_1, SQNEG_2, "qneg", true, N, kAll, kAll, true},
        {SQSHL_reg_1, SQSHL_reg_2, "qshlv", true, NM, kAll, kAll, true},        {UQSHL_reg_1, UQSHL_reg_2, "qshlv", false, NM, kAll, kAll, true},
        {"01011110zz1mmmmm010111nnnnnddddd", "0Q001110zz1mmmmm010111nnnnnddddd", "qrshlv", true, NM, kAll, kAll, true},        // sqrshl
        {"01111110zz1mmmmm010111nnnnnddddd", "0Q101110zz1mmmmm010111nnnnnddddd", "qrshlv", false, NM, kAll, kAll, true},       // uqrshl
        {SQDMULH_vec_1, SQDMULH_vec_2, "qdmulh", true, NM, kMiddle, kMiddle, true}, {SQRDMULH_vec_1, SQRDMULH_vec_2, "qrdmulh", true, NM, kMiddle, kMiddle, true},
    };
    if (emit_lanes(w, i, kTable)) return true;

    const uint32_t d = rd(i), n = rn(i), m = rm(i), size = i.bits(23, 22);
    const bool scalar = one_lane(i), upper = full(i) && !scalar;
    const Shift s = shift(i);
    // To the left by a number.
    struct Left { Key scalar, vector; const char* name; bool sign; };
    static constexpr Left kLeft[] = {{SQSHL_imm_1, SQSHL_imm_2, "qshl", true}, {UQSHL_imm_1, UQSHL_imm_2, "qshl", false}, {SQSHLU_1, SQSHLU_2, "qshlu", false}};
    for (const Left& r : kLeft) {
        if (!(scalar ? r.scalar : r.vector).is(i)) continue;
        if (scalar && i.bits(22, 19) == 0) w.refuse(i, kReserved);                               // in the vector form these bits are movi
        else if (!scalar && s.size == 3 && !full(i)) w.refuse(i, kNoPair);
        else w.line("c.v[{}] = a64_{}{}(c, c.v[{}], {});", d, r.name, shape(i, r.sign, s.size), n, s.left);
        return true;
    }
    // To half the size, with a shift to the right and without. The type is that of the result.
    struct Narrow { Key scalar, vector; const char* name; bool sign, shifts; };
    static constexpr Narrow kNarrow[] = {
        {SQXTN_1, SQXTN_2, "qxtn", true, false},                                {UQXTN_1, UQXTN_2, "qxtn", false, false},
        {SQXTUN_1, SQXTUN_2, "qxtun", false, false},                            {SQSHRN_1, SQSHRN_2, "qshrn", true, true},
        {UQSHRN_1, UQSHRN_2, "qshrn", false, true},                             {SQSHRUN_1, SQSHRUN_2, "qshrun", false, true},
        {"010111110IIIIiii100111nnnnnddddd", SQRSHRN_2, "qrshrn", true, true},  {"011111110IIIIiii100111nnnnnddddd", UQRSHRN_2, "qrshrn", false, true},
        {"011111110IIIIiii100011nnnnnddddd", SQRSHRUN_2, "qrshrun", false, true},
    };
    for (const Narrow& r : kNarrow) {
        if (!(scalar ? r.scalar : r.vector).is(i)) continue;
        const uint32_t to = r.shifts ? s.size : size;
        if (to == 3) w.refuse(i, kNoSize);
        else if (scalar && r.shifts && i.bits(22, 19) == 0) w.refuse(i, kReserved);
        else {
            const std::string type = scalar ? shape(r.sign, to, 1) : fmt::format("<{}>", kind(r.sign, to));
            narrowed(w, i, fmt::format("a64_{}{}(c, c.v[{}]{})", r.name, type, n, r.shifts ? fmt::format(", {}", s.right) : ""));
        }
        return true;
    }
    // Doubled products of twice the size, added to what is there or taken away.
    struct Long { Key scalar, vector; const char* name; bool into; };
    static constexpr Long kLong[] = {
        {"01011110zz1mmmmm110100nnnnnddddd", SQDMULL_vec_2, "qdmull", false},
        {"01011110zz1mmmmm100100nnnnnddddd", "0Q001110zz1mmmmm100100nnnnnddddd", "qdmlal", true},
        {"01011110zz1mmmmm101100nnnnnddddd", "0Q001110zz1mmmmm101100nnnnnddddd", "qdmlsl", true},
    };
    for (const Long& r : kLong) {
        if (!(scalar ? r.scalar : r.vector).is(i)) continue;
        if (size == 0 || size == 3) return w.refuse(i, kNoSize), true;
        const std::string type = scalar ? shape(true, size, 1) : fmt::format("<{}>", kind(true, size));
        w.line("c.v[{}] = a64_{}{}(c, {}{}, {});", d, r.name, type, r.into ? v(d) + ", " : "", half(upper, n), half(upper, m));
        return true;
    }
    return false;
}

}  // namespace nue::legacy::arm::tool::a64::simd
