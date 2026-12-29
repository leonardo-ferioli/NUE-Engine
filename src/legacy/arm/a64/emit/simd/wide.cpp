// Results whose lanes have twice the size of the operands', and half of it. The long forms read the lower half of their operands, or with a 2 in the name the upper one;
// the narrow ones write the lower half and clear the upper one, or with a 2 write the upper half and keep the lower one.
#include "a64/emit/simd/simd.hpp"

namespace nue::legacy::arm::tool::a64::simd {

bool emit_widening(Writer& w, const Insn& i) {
    using enum A64Op;
    const uint32_t d = rd(i), n = rn(i), m = rm(i), size = i.bits(23, 22);
    const bool upper = full(i);

    struct Long { Key key; const char* name; bool sign, into, whole; };                          // into: d takes part; whole: n is a register of wide lanes already
    static constexpr Long kLong[] = {
        {SADDL, "addl", true, false, false},    {UADDL, "addl", false, false, false},   {SSUBL, "subl", true, false, false},    {USUBL, "subl", false, false, false},
        {SADDW, "addw", true, false, true},     {UADDW, "addw", false, false, true},    {SSUBW, "subw", true, false, true},     {USUBW, "subw", false, false, true},
        {SABDL, "abdl", true, false, false},    {UABDL, "abdl", false, false, false},   {SABAL, "abal", true, true, false},     {UABAL, "abal", false, true, false},
        {SMULL_vec, "mull", true, false, false}, {UMULL_vec, "mull", false, false, false}, {SMLAL_vec, "mlal", true, true, false}, {UMLAL_vec, "mlal", false, true, false},
        {SMLSL_vec, "mlsl", true, true, false}, {UMLSL_vec, "mlsl", false, true, false},
    };
    for (const Long& r : kLong) {
        if (!r.key.is(i)) continue;
        if (size == 3) return w.refuse(i, kNoSize), true;
        w.line("c.v[{}] = a64_{}<{}>({}{}, {});", d, r.name, kind(r.sign, size), r.into ? v(d) + ", " : "", half(upper && !r.whole, n), half(upper, m));
        return true;
    }
    struct Narrow { A64Op op; const char* name; };
    static constexpr Narrow kNarrow[] = {{ADDHN, "addhn"}, {RADDHN, "raddhn"}, {SUBHN, "subhn"}, {RSUBHN, "rsubhn"}};
    for (const Narrow& r : kNarrow) {
        if (!i.is(r.op)) continue;
        if (size == 3) w.refuse(i, kNoSize);
        else narrowed(w, i, fmt::format("a64_{}<{}>(c.v[{}], c.v[{}])", r.name, kind(false, size), n, m));
        return true;
    }
    const Shift s = shift(i);
    switch (i.op()) {
        case PMULL:
            if (size == 0) w.line("c.v[{}] = a64_pmull({}, {});", d, half(upper, n), half(upper, m));
            else if (size == 3) w.line("c.v[{0}] = a64_pmull64(a64_lane<uint64_t>(c.v[{1}], {3}), a64_lane<uint64_t>(c.v[{2}], {3}));", d, n, m, upper ? 1 : 0);
            else w.refuse(i, kNoSize);
            return true;
        case XTN:
            if (size == 3) w.refuse(i, kNoSize);
            else narrowed(w, i, fmt::format("a64_xtn<{}>(c.v[{}])", kind(false, size), n));
            return true;
        case SHLL:                                                                               // by the whole lane
            if (size == 3) w.refuse(i, kNoSize);
            else w.line("c.v[{}] = a64_shll<{}>({}, {});", d, kind(false, size), half(upper, n), 8u << size);
            return true;
        case SSHLL: case USHLL:                                                                  // sxtl and uxtl are these by 0
            if (s.size == 3) w.refuse(i, kNoSize);
            else w.line("c.v[{}] = a64_shll<{}>({}, {});", d, kind(i.is(SSHLL), s.size), half(upper, n), s.left);
            return true;
        case SHRN: case RSHRN:
            if (s.size == 3) w.refuse(i, kNoSize);
            else narrowed(w, i, fmt::format("a64_{}<{}>(c.v[{}], {})", i.is(SHRN) ? "shrn" : "rshrn", kind(false, s.size), n, s.right));
            return true;
        default: return false;
    }
}

}  // namespace nue::legacy::arm::tool::a64::simd
