// Scalar floating point: each instruction becomes one call of nue_legacy/arm/a64/float.h. FLOAT.md beside this file says what these keep of the processor, and what not.
//
// A scalar result clears the rest of its vector register: a64_v(number) is a register with the number in it and nothing else. The scalar forms of Advanced SIMD (scvtf
// s0, s1; fabd; fmulx; faddp and their like) belong to simd.cpp.
#include "a64/emit/writer.hpp"

#include <cmath>

namespace nue::legacy::arm::tool::a64 {
namespace {

enum class Kind : uint8_t { Move, Bits, One, Two, Three, Whole, ToInteger, ToFixed, FromInteger, FromFixed, Compare, CompareIf, Select, Constant, Size, General };
struct Form {
    A64Op op;
    Kind kind;
    const char* name = "";                              // in float.h, without a64_ and the size
    const char* rounding = "";
};
constexpr Form kForms[] = {
    {A64Op::FMOV_float, Kind::Move}, {A64Op::FMOV_float_imm, Kind::Constant}, {A64Op::FMOV_float_gen, Kind::General}, {A64Op::FCVT_float, Kind::Size},
    {A64Op::FABS_float, Kind::Bits, "fabs"}, {A64Op::FNEG_float, Kind::Bits, "fneg"}, {A64Op::FSQRT_float, Kind::One, "fsqrt"},
    {A64Op::FADD_float, Kind::Two, "fadd"}, {A64Op::FSUB_float, Kind::Two, "fsub"}, {A64Op::FMUL_float, Kind::Two, "fmul"}, {A64Op::FNMUL_float, Kind::Two, "fnmul"},
    {A64Op::FDIV_float, Kind::Two, "fdiv"}, {A64Op::FMAX_float, Kind::Two, "fmax"}, {A64Op::FMIN_float, Kind::Two, "fmin"}, {A64Op::FMAXNM_float, Kind::Two, "fmaxnm"},
    {A64Op::FMINNM_float, Kind::Two, "fminnm"},
    {A64Op::FMADD_float, Kind::Three, "fmadd"}, {A64Op::FMSUB_float, Kind::Three, "fmsub"}, {A64Op::FNMADD_float, Kind::Three, "fnmadd"}, {A64Op::FNMSUB_float, Kind::Three, "fnmsub"},
    {A64Op::FRINTN_float, Kind::Whole, "frint", "kA64ToNearest"}, {A64Op::FRINTP_float, Kind::Whole, "frint", "kA64Up"}, {A64Op::FRINTM_float, Kind::Whole, "frint", "kA64Down"},
    {A64Op::FRINTZ_float, Kind::Whole, "frint", "kA64TowardsZero"}, {A64Op::FRINTA_float, Kind::Whole, "frint", "kA64Away"},
    {A64Op::FRINTX_float, Kind::Whole, "frint", "kA64ByModeExact"}, {A64Op::FRINTI_float, Kind::Whole, "frint", "kA64ByMode"},
    {A64Op::FCVTNS_float, Kind::ToInteger, "fcvts", "kA64ToNearest"}, {A64Op::FCVTNU_float, Kind::ToInteger, "fcvtu", "kA64ToNearest"},
    {A64Op::FCVTPS_float, Kind::ToInteger, "fcvts", "kA64Up"}, {A64Op::FCVTPU_float, Kind::ToInteger, "fcvtu", "kA64Up"},
    {A64Op::FCVTMS_float, Kind::ToInteger, "fcvts", "kA64Down"}, {A64Op::FCVTMU_float, Kind::ToInteger, "fcvtu", "kA64Down"},
    {A64Op::FCVTZS_float_int, Kind::ToInteger, "fcvts", "kA64TowardsZero"}, {A64Op::FCVTZU_float_int, Kind::ToInteger, "fcvtu", "kA64TowardsZero"},
    {A64Op::FCVTAS_float, Kind::ToInteger, "fcvts", "kA64Away"}, {A64Op::FCVTAU_float, Kind::ToInteger, "fcvtu", "kA64Away"},
    {A64Op::FCVTZS_float_fix, Kind::ToFixed, "fcvts", "kA64TowardsZero"}, {A64Op::FCVTZU_float_fix, Kind::ToFixed, "fcvtu", "kA64TowardsZero"},
    {A64Op::SCVTF_float_int, Kind::FromInteger, "scvtf"}, {A64Op::UCVTF_float_int, Kind::FromInteger, "ucvtf"},
    {A64Op::SCVTF_float_fix, Kind::FromFixed, "scvtf"}, {A64Op::UCVTF_float_fix, Kind::FromFixed, "ucvtf"},
    {A64Op::FCMP_float, Kind::Compare, "fcmp"}, {A64Op::FCMPE_float, Kind::Compare, "fcmpe"}, {A64Op::FCCMP_float, Kind::CompareIf, "fcmp"}, {A64Op::FCCMPE_float, Kind::CompareIf, "fcmpe"},
    {A64Op::FCSEL_float, Kind::Select},
};
const Form* form_of(A64Op op) {
    for (const Form& f : kForms) if (f.op == op) return &f;
    return nullptr;
}

constexpr const char* kNoHalves = "arithmetic with halves came with ARMv8.2, and this processor has none";
constexpr const char* kNoSize = "a size that no number has";

// The 8 bits of fmov: a sign, 3 bits of an exponent from -3 to 4, 4 bits behind the point. Every one of them has at most seven decimals.
std::string constant(uint32_t bits, bool wide) {
    const double size = std::ldexp(16 + (bits & 15), int((bits >> 4 & 7) ^ 4) - 3 - 4);
    std::string text = fmt::format("{:.7f}", bits & 0x80 ? -size : size);
    while (text.back() == '0' && text[text.size() - 2] != '.') text.pop_back();
    return wide ? text : text + "f";
}

// fmov between the two kinds of registers: s and w, d and x, and the upper half of a vector register with x.
void general(Writer& w, const Insn& i) {
    const bool wide = i.bits(31, 31), upper = i.bits(19, 19), to_vector = i.bits(16, 16);
    const uint32_t size = i.bits(23, 22), n = i.bits(9, 5), d = i.bits(4, 0);
    if (size == 3 && !upper) return w.refuse(i, kNoHalves);
    if (upper ? size != 2 || !wide : size != uint32_t(wide)) return w.refuse(i, "no two registers of these sizes are joined");
    if (upper) {
        if (to_vector) w.line("c.v[{}] = a64_pair(uint64_t(c.v[{}]), {});", d, d, w.x(n));
        else w.set(true, d, fmt::format("uint64_t(c.v[{}] >> 64)", n));
    } else if (to_vector) w.line("c.v[{}] = {};", d, w.r(wide, n));
    else w.set(true, d, fmt::format("{}(c.v[{}])", wide ? "uint64_t" : "uint32_t", n));
}
// fcvt: from bits 23 and 22 to bits 16 and 15, each a size.
void between_sizes(Writer& w, const Insn& i) {
    static constexpr char kLetter[] = {'s', 'd', 0, 'h'};
    const char from = kLetter[i.bits(23, 22)], to = kLetter[i.bits(16, 15)];
    const uint32_t n = i.bits(9, 5), d = i.bits(4, 0);
    if (!from || !to || from == to) return w.refuse(i, kNoSize);
    const std::string source = from == 'h' ? fmt::format("uint16_t(c.v[{}])", n) : fmt::format("a64_{}(c.v[{}])", from, n);
    const std::string call = fmt::format("a64_fcvt_{}_{}(c, {})", to, from, source);
    if (to == 'h') w.line("c.v[{}] = {};", d, call);
    else w.line("c.v[{}] = a64_v({});", d, call);
}

}  // namespace

bool emit_float(Writer& w, const Insn& i) {
    const Form* const f = form_of(i.op());
    if (!f) return false;
    if (f->kind == Kind::General) return general(w, i), true;
    if (f->kind == Kind::Size) return between_sizes(w, i), true;
    const uint32_t size = i.bits(23, 22), d = i.bits(4, 0);
    if (size > 1) return w.refuse(i, size == 3 ? kNoHalves : kNoSize), true;

    const char s = size ? 'd' : 's';
    const auto v = [s](uint32_t r) { return fmt::format("a64_{}(c.v[{}])", s, r); };
    const std::string n = v(i.bits(9, 5)), m = v(i.bits(20, 16));
    const bool wide = i.bits(31, 31);                                                            // of the integer
    const uint32_t bits = wide ? 64 : 32, behind = 64 - i.bits(15, 10), cond = i.bits(15, 12);
    if ((f->kind == Kind::ToFixed || f->kind == Kind::FromFixed) && behind > bits) return w.refuse(i, "more bits behind the point than the integer has"), true;
    switch (f->kind) {
        case Kind::Move: w.line("c.v[{}] = a64_v({});", d, n); break;
        case Kind::Constant: w.line("c.v[{}] = a64_v({});", d, constant(i.bits(20, 13), size)); break;
        case Kind::Bits: w.line("c.v[{}] = a64_v(a64_{}_{}({}));", d, f->name, s, n); break;
        case Kind::One: w.line("c.v[{}] = a64_v(a64_{}_{}(c, {}));", d, f->name, s, n); break;
        case Kind::Two: w.line("c.v[{}] = a64_v(a64_{}_{}(c, {}, {}));", d, f->name, s, n, m); break;
        case Kind::Three: w.line("c.v[{}] = a64_v(a64_{}_{}(c, {}, {}, {}));", d, f->name, s, n, m, v(i.bits(14, 10))); break;
        case Kind::Whole: w.line("c.v[{}] = a64_v(a64_{}_{}(c, {}, {}));", d, f->name, s, n, f->rounding); break;
        case Kind::ToInteger: w.set(true, d, fmt::format("a64_{}_{}<{}>(c, {}, {})", f->name, s, bits, n, f->rounding)); break;
        case Kind::ToFixed: w.set(true, d, fmt::format("a64_{}_{}<{}>(c, {}, {}, {})", f->name, s, bits, n, f->rounding, behind)); break;
        case Kind::FromInteger: w.line("c.v[{}] = a64_v(a64_{}_{}<{}>(c, {}));", d, f->name, s, bits, w.r(wide, i.bits(9, 5))); break;
        case Kind::FromFixed: w.line("c.v[{}] = a64_v(a64_{}_{}<{}>(c, {}, {}));", d, f->name, s, bits, w.r(wide, i.bits(9, 5)), behind); break;
        case Kind::Compare: w.line("a64_{}_{}(c, {}, {});", f->name, s, n, i.bits(3, 3) ? (size ? "0.0" : "0.0f") : m); break;
        case Kind::CompareIf: {
            const std::string compare = fmt::format("a64_{}_{}(c, {}, {});", f->name, s, n, m);
            if (cond >= 14) w.line("{}", compare);
            else w.line("if ({}) {} else a64_set_flags(c, {});", w.condition(cond), compare, i.bits(3, 0));
            break;
        }
        case Kind::Select:
            if (cond >= 14) w.line("c.v[{}] = a64_v({});", d, n);
            else w.line("c.v[{}] = a64_v({} ? {} : {});", d, w.condition(cond), n, m);
            break;
        case Kind::General: case Kind::Size: break;
    }
    return true;
}

}  // namespace nue::legacy::arm::tool::a64
