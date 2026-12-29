// Arithmetic of whole numbers in lanes of one size. What stops at the largest number is in saturate.cpp, what changes the size in wide.cpp.
#include "a64/emit/simd/simd.hpp"

namespace nue::legacy::arm::tool::a64::simd {

bool emit_integers(Writer& w, const Insn& i) {
    using enum A64Op;
    using enum Operands;
    static constexpr Lanes kTable[] = {
        {ADD_1, ADD_vector, "add", false, NM, kAll, k64},   {SUB_1, SUB_2, "sub", false, NM, kAll, k64},         {NEG_1, NEG_2, "neg", false, N, kAll, k64},
        {ABS_1, ABS_2, "abs", true, N, kAll, k64},          {{}, MUL_vec, "mul", false, NM, kNot64},             {{}, PMUL, "pmul", false, NM, k8},
        {{}, MLA_vec, "mla", false, DNM, kNot64},           {{}, MLS_vec, "mls", false, DNM, kNot64},
        {{}, SMAX, "max", true, NM, kNot64},                {{}, UMAX, "max", false, NM, kNot64},                {{}, SMIN, "min", true, NM, kNot64},
        {{}, UMIN, "min", false, NM, kNot64},               {{}, SABD, "abd", true, NM, kNot64},                 {{}, UABD, "abd", false, NM, kNot64},
        {{}, SABA, "aba", true, DNM, kNot64},               {{}, UABA, "aba", false, DNM, kNot64},
        {{}, SHADD, "hadd", true, NM, kNot64},              {{}, UHADD, "hadd", false, NM, kNot64},              {{}, SRHADD, "rhadd", true, NM, kNot64},
        {{}, URHADD, "rhadd", false, NM, kNot64},           {{}, SHSUB, "hsub", true, NM, kNot64},               {{}, UHSUB, "hsub", false, NM, kNot64},
        {{}, ADDP_vec, "addp", false, NM, kAll},            {{}, SMAXP, "maxp", true, NM, kNot64},               {{}, UMAXP, "maxp", false, NM, kNot64},
        {{}, SMINP, "minp", true, NM, kNot64},              {{}, UMINP, "minp", false, NM, kNot64},
        {{}, CLS_asimd, "cls", true, N, kNot64},            {{}, CLZ_asimd, "clz", false, N, kNot64},
        {{}, SADDLP, "addlp", true, N, kNot64},             {{}, UADDLP, "addlp", false, N, kNot64},             // these two and the next give lanes of twice the size: the type
        {{}, SADALP, "adalp", true, DN, kNot64},            {{}, UADALP, "adalp", false, DN, kNot64},            // is that of the operand
    };
    if (emit_lanes(w, i, kTable)) return true;

    const uint32_t d = rd(i), n = rn(i), size = i.bits(23, 22);
    const auto counted = [&](const char* name, uint32_t count) { w.line("c.v[{}] = a64_{}<{}>(c.v[{}]);", d, name, count, n); };
    switch (i.op()) {
        case CNT:
            if (size) w.refuse(i, kNoSize);
            else counted("cnt", lanes(i, 0));
            return true;
        case RBIT_asimd: counted("rbit", lanes(i, 0)); return true;                             // the field of the size is part of its name: these are bytes
        case URECPE: case URSQRTE:
            if (size != 2) w.refuse(i, kNoSize);
            else counted(i.is(URECPE) ? "urecpe" : "ursqrte", lanes(i, 2));
            return true;
        case ADDP_pair:
            if (size != 3) w.refuse(i, kNoSize);
            else w.line("c.v[{0}] = a64_addp<uint64_t, 1>(c.v[{1}], c.v[{1}]);", d, n);
            return true;
        default: return false;
    }
}

}  // namespace nue::legacy::arm::tool::a64::simd
