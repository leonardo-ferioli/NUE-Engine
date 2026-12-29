// A whole register made into one lane: sums, the largest and the smallest.
#include "a64/emit/simd/simd.hpp"

namespace nue::legacy::arm::tool::a64::simd {

bool emit_across(Writer& w, const Insn& i) {
    using enum A64Op;
    struct Row { A64Op op; const char* name; bool sign; };
    static constexpr Row kIntegers[] = {{ADDV, "addv", false}, {SADDLV, "addlv", true}, {UADDLV, "addlv", false}, {SMAXV, "maxv", true}, {UMAXV, "maxv", false},
                                        {SMINV, "minv", true}, {UMINV, "minv", false}};
    static constexpr Row kNumbers[] = {{FMAXV_2, "fmaxv", true}, {FMINV_2, "fminv", true}, {FMAXNMV_2, "fmaxnmv", true}, {FMINNMV_2, "fminnmv", true}};
    const uint32_t size = i.bits(23, 22);
    for (const Row& r : kIntegers) {
        if (!i.is(r.op)) continue;
        if (size == 3 || (size == 2 && !full(i))) w.refuse(i, kNoSize);                          // two lanes need no such instruction
        else w.line("c.v[{}] = a64_{}{}(c.v[{}]);", rd(i), r.name, shape(i, r.sign, size), rn(i));
        return true;
    }
    for (const Row& r : kNumbers) {
        if (!i.is(r.op)) continue;
        if (i.bits(22, 22) || !full(i)) w.refuse(i, kNoSize);
        else w.line("c.v[{}] = a64_{}(c, c.v[{}]);", rd(i), r.name, rn(i));
        return true;
    }
    return false;
}

}  // namespace nue::legacy::arm::tool::a64::simd
