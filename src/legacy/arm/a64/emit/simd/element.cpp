// Products of every lane of one register with one lane of another.
#include "a64/emit/simd/simd.hpp"

namespace nue::legacy::arm::tool::a64::simd {
namespace {

enum class Way : uint8_t { Same, Long, Saturating, SaturatingLong };
struct Integer { Key scalar, vector; const char* name; bool sign, into; Way way; };
void integer(Writer& w, const Insn& i, const Integer& r) {
    const uint32_t d = rd(i), n = rn(i), size = i.bits(23, 22), high = i.bits(11, 11), low = i.bits(21, 21), last = i.bits(20, 20);        // H, L and M
    if (size != 1 && size != 2) return w.refuse(i, kNoSize);
    // Lanes of 16 bits need three bits of number, and there are only sixteen registers left to name.
    const uint32_t m = size == 1 ? i.bits(19, 16) : rm(i), lane = size == 1 ? high << 2 | low << 1 | last : high << 1 | low;
    const bool keeps = r.way == Way::Same || r.way == Way::Saturating, scalar = one_lane(i);
    const std::string shaped = keeps ? shape(i, r.sign, size) : scalar ? shape(r.sign, size, 1) : fmt::format("<{}>", kind(r.sign, size));
    w.line("c.v[{}] = a64_{}{}({}{}{}, a64_dup_lane<{}>(c.v[{}], {}));", d, r.name, shaped, r.way == Way::Saturating || r.way == Way::SaturatingLong ? "c, " : "", r.into ? v(d) + ", " : "",
           half(!keeps && !scalar && full(i), n), kind(r.sign, size), m, lane);
}

struct Number { Key scalar, vector; const char* name; const char* one; bool into; };           // one: the scalar function, which takes its operands in another order
void number(Writer& w, const Insn& i, const Number& r) {
    const uint32_t d = rd(i), n = rn(i), m = rm(i), high = i.bits(11, 11), low = i.bits(21, 21);
    const bool wide = i.bits(22, 22);
    if (wide && low) return w.refuse(i, kReserved);
    if (wide && !one_lane(i) && !full(i)) return w.refuse(i, kNoPair);
    const uint32_t lane = wide ? high : high << 1 | low;
    if (one_lane(i)) {
        const char s = wide ? 'd' : 's';
        w.line("c.v[{}] = a64_v(a64_{}_{}(c, a64_{}(c.v[{}]), a64_lane<{}>(c.v[{}], {}){}));", d, r.one, s, s, n, wide ? "double" : "float", m, lane,
               r.into ? fmt::format(", a64_{}(c.v[{}])", s, d) : "");
    } else w.line("c.v[{}] = a64_{}{}(c, {}c.v[{}], a64_dup_lane<{}>(c.v[{}], {}));", d, r.name, number_shape(i, wide), r.into ? v(d) + ", " : "", n, kind(false, wide ? 3 : 2), m, lane);
}

}  // namespace

bool emit_elements(Writer& w, const Insn& i) {
    using enum A64Op;
    static constexpr Integer kIntegers[] = {
        {{}, MUL_elt, "mul", false, false, Way::Same},              {{}, MLA_elt, "mla", false, true, Way::Same},               {{}, MLS_elt, "mls", false, true, Way::Same},
        {{}, SMULL_elt, "mull", true, false, Way::Long},            {{}, UMULL_elt, "mull", false, false, Way::Long},           {{}, SMLAL_elt, "mlal", true, true, Way::Long},
        {{}, UMLAL_elt, "mlal", false, true, Way::Long},            {{}, SMLSL_elt, "mlsl", true, true, Way::Long},             {{}, UMLSL_elt, "mlsl", false, true, Way::Long},
        {SQDMULH_elt_1, SQDMULH_elt_2, "qdmulh", true, false, Way::Saturating},     {SQRDMULH_elt_1, SQRDMULH_elt_2, "qrdmulh", true, false, Way::Saturating},
        {SQDMULL_elt_1, SQDMULL_elt_2, "qdmull", true, false, Way::SaturatingLong},
        {"01011111zzLMmmmm0011H0nnnnnddddd", "0Q001111zzLMmmmm0011H0nnnnnddddd", "qdmlal", true, true, Way::SaturatingLong},
        {"01011111zzLMmmmm0111H0nnnnnddddd", "0Q001111zzLMmmmm0111H0nnnnnddddd", "qdmlsl", true, true, Way::SaturatingLong},
    };
    static constexpr Number kNumbers[] = {
        {FMUL_elt_2, FMUL_elt_4, "fmul", "fmul", false},
        {FMULX_elt_2, FMULX_elt_4, "fmulx", "fmulx", false},
        {FMLA_elt_2, FMLA_elt_4, "fmla", "fmadd", true},
        {FMLS_elt_2, FMLS_elt_4, "fmls", "fmsub", true},
    };
    for (const Integer& r : kIntegers) if ((one_lane(i) ? r.scalar : r.vector).is(i)) return integer(w, i, r), true;
    for (const Number& r : kNumbers) if ((one_lane(i) ? r.scalar : r.vector).is(i)) return number(w, i, r), true;
    return false;
}

}  // namespace nue::legacy::arm::tool::a64::simd
