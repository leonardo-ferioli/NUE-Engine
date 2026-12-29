// Between floating point and whole numbers, and between the sizes of floating point. The scalar forms here are those whose integer is in a vector register too; the ones
// with a general register are float.cpp's.
#include "a64/emit/simd/simd.hpp"

namespace nue::legacy::arm::tool::a64::simd {

bool emit_conversions(Writer& w, const Insn& i) {
    using enum A64Op;
    struct Row { Key scalar, vector; const char* name; const char* rounding; };
    static constexpr Row kWhole[] = {                                                            // to a whole number that stays floating point; the scalar ones are float.cpp's
        {{}, FRINTN_2, "frint", "kA64ToNearest"}, {{}, FRINTP_2, "frint", "kA64Up"}, {{}, FRINTM_2, "frint", "kA64Down"}, {{}, FRINTZ_2, "frint", "kA64TowardsZero"},
        {{}, FRINTA_2, "frint", "kA64Away"}, {{}, FRINTX_2, "frint", "kA64ByModeExact"}, {{}, FRINTI_2, "frint", "kA64ByMode"},
    };
    static constexpr Row kTo[] = {
        {FCVTNS_2, FCVTNS_4, "fcvts", "kA64ToNearest"},         {FCVTNU_2, FCVTNU_4, "fcvtu", "kA64ToNearest"},
        {FCVTPS_2, FCVTPS_4, "fcvts", "kA64Up"},                {FCVTPU_2, FCVTPU_4, "fcvtu", "kA64Up"},
        {FCVTMS_2, FCVTMS_4, "fcvts", "kA64Down"},              {FCVTMU_2, FCVTMU_4, "fcvtu", "kA64Down"},
        {FCVTAS_2, FCVTAS_4, "fcvts", "kA64Away"},              {FCVTAU_2, FCVTAU_4, "fcvtu", "kA64Away"},
        {FCVTZS_int_2, FCVTZS_int_4, "fcvts", "kA64TowardsZero"}, {FCVTZU_int_2, FCVTZU_int_4, "fcvtu", "kA64TowardsZero"},
        {FCVTZS_fix_1, FCVTZS_fix_2, "fcvts", "kA64TowardsZero"}, {FCVTZU_fix_1, FCVTZU_fix_2, "fcvtu", "kA64TowardsZero"},        // the last two have bits behind the point
    };
    static constexpr Row kFrom[] = {
        {SCVTF_int_2, SCVTF_int_4, "scvtf", nullptr}, {UCVTF_int_2, UCVTF_int_4, "ucvtf", nullptr},
        {SCVTF_fix_1, SCVTF_fix_2, "scvtf", nullptr}, {UCVTF_fix_1, UCVTF_fix_2, "ucvtf", nullptr},
    };
    const uint32_t d = rd(i), n = rn(i);
    const bool scalar = one_lane(i);
    const auto find = [&](std::span<const Row> table) -> const Row* {
        for (const Row& r : table) if ((scalar ? r.scalar : r.vector).is(i)) return &r;
        return nullptr;
    };
    if (const Row* const r = find(kWhole)) {
        const bool wide = i.bits(22, 22);
        if (wide && !full(i)) w.refuse(i, kNoPair);
        else w.line("c.v[{}] = a64_frint{}(c, c.v[{}], {});", d, number_shape(i, wide), n, r->rounding);
        return true;
    }
    const Row* const to = find(kTo);
    const Row* const from = to ? nullptr : find(kFrom);
    if (to || from) {
        const Row& r = to ? *to : *from;
        // Bit 10 is set in the class of the shifts by a number, where the forms with bits behind the point are, and clear in that of the others.
        const bool point = i.bits(10, 10);
        const Shift s = shift(i);
        const bool wide = point ? s.size == 3 : i.bits(22, 22);
        if (point && s.size < 2) return w.refuse(i, s.size == 1 ? kNoHalves : kReserved), true;
        if (wide && !scalar && !full(i)) return w.refuse(i, kNoPair), true;
        const std::string behind = point ? fmt::format(", {}", s.right) : "";
        const char letter = wide ? 'd' : 's';
        const uint32_t bits = wide ? 64 : 32;
        if (to && scalar) w.line("c.v[{}] = a64_{}_{}<{}>(c, a64_{}(c.v[{}]), {}{});", d, r.name, letter, bits, letter, n, r.rounding, behind);
        else if (to) w.line("c.v[{}] = a64_{}{}(c, c.v[{}], {}{});", d, r.name, number_shape(i, wide), n, r.rounding, behind);
        else if (scalar) w.line("c.v[{}] = a64_v(a64_{}_{}<{}>(c, uint{}_t(c.v[{}]){}));", d, r.name, letter, bits, bits, n, behind);
        else w.line("c.v[{}] = a64_{}{}(c, c.v[{}]{});", d, r.name, number_shape(i, wide), n, behind);
        return true;
    }
    const bool wide = i.bits(22, 22);                                                            // of the larger of the two sizes: double, or single
    switch (i.op()) {
        case FCVTL: w.line("c.v[{}] = a64_fcvtl_{}(c, {});", d, wide ? "d_s" : "s_h", half(full(i), n)); return true;
        case FCVTN: narrowed(w, i, fmt::format("a64_fcvtn_{}(c, c.v[{}])", wide ? "s_d" : "h_s", n)); return true;
        case FCVTXN_1: case FCVTXN_2:
            if (!wide) w.refuse(i, kNoSize);
            else if (scalar) w.line("c.v[{}] = a64_v(a64_fcvtx_s_d(c, a64_d(c.v[{}])));", d, n);
            else narrowed(w, i, fmt::format("a64_fcvtxn_s_d(c, c.v[{}])", n));
            return true;
        default: return false;
    }
}

}  // namespace nue::legacy::arm::tool::a64::simd
