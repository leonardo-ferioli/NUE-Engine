// Shifts of lanes that keep their size, by a number and by a register. Those that stop at the largest number are in saturate.cpp, those that change the size in wide.cpp.
#include "a64/emit/simd/simd.hpp"

namespace nue::legacy::arm::tool::a64::simd {

bool emit_shifts(Writer& w, const Insn& i) {
    using enum A64Op;
    using enum Operands;
    static constexpr Lanes kByRegister[] = {
        {SSHL_1, SSHL_2, "shlv", true, NM, kAll, k64},
        {USHL_1, USHL_2, "shlv", false, NM, kAll, k64},
        {SRSHL_1, SRSHL_2, "rshlv", true, NM, kAll, k64},
        {URSHL_1, URSHL_2, "rshlv", false, NM, kAll, k64},
    };
    if (emit_lanes(w, i, kByRegister)) return true;

    struct ByNumber { Key scalar, vector; const char* name; bool sign, left, into; };              // into: what is in the register takes part
    static constexpr ByNumber kByNumber[] = {
        {SSHR_1, SSHR_2, "shr", true, false, false},    {USHR_1, USHR_2, "shr", false, false, false},   {SRSHR_1, SRSHR_2, "rshr", true, false, false},
        {URSHR_1, URSHR_2, "rshr", false, false, false}, {SSRA_1, SSRA_2, "sra", true, false, true},     {USRA_1, USRA_2, "sra", false, false, true},
        {SRSRA_1, SRSRA_2, "rsra", true, false, true},  {URSRA_1, URSRA_2, "rsra", false, false, true}, {SRI_1, SRI_2, "sri", false, false, true},
        {SHL_1, SHL_2, "shl", false, true, false},      {SLI_1, SLI_2, "sli", false, true, true},
    };
    for (const ByNumber& r : kByNumber) {
        if (!(one_lane(i) ? r.scalar : r.vector).is(i)) continue;
        const Shift s = shift(i);
        if (one_lane(i) && s.size != 3) return w.refuse(i, kNoSize), true;
        if (!one_lane(i) && s.size == 3 && !full(i)) return w.refuse(i, kNoPair), true;
        w.line("c.v[{}] = a64_{}{}({}c.v[{}], {});", rd(i), r.name, shape(i, r.sign, s.size), r.into ? v(rd(i)) + ", " : "", rn(i), r.left ? s.left : s.right);
        return true;
    }
    return false;
}

}  // namespace nue::legacy::arm::tool::a64::simd
