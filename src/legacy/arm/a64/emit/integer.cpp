#include "a64/emit/writer.hpp"

#include <bit>

namespace nue::legacy::arm::tool::a64 {
namespace {

// A logical immediate: a run of ones, rotated, repeated over the register. Empty optional for the encodings that mean nothing.
bool bitmask(uint32_t n, uint32_t immr, uint32_t imms, bool wide, uint64_t& out) {
    const uint32_t len = 31 - uint32_t(std::countl_zero(uint32_t(n << 6 | (~imms & 63)) | 0u));
    if ((n << 6 | (~imms & 63)) == 0 || len == 0) return false;
    const uint32_t size = 1u << len, s = imms & (size - 1), turn = immr & (size - 1);
    if (s == size - 1 || (!wide && size > 32)) return false;
    uint64_t v = (uint64_t(1) << (s + 1)) - 1;
    const uint64_t mask = size == 64 ? ~uint64_t(0) : (uint64_t(1) << size) - 1;
    if (turn) v = ((v >> turn) | (v << (size - turn))) & mask;
    for (uint32_t w = size; w < 64; w *= 2) v |= v << w;
    out = wide ? v : v & 0xFFFFFFFF;
    return true;
}
std::string number(bool wide, uint64_t v) { return wide ? fmt::format("0x{:X}ull", v) : fmt::format("0x{:X}u", uint32_t(v)); }
const char* type(bool wide) { return wide ? "uint64_t" : "uint32_t"; }
const char* signed_type(bool wide) { return wide ? "int64_t" : "int32_t"; }

}  // namespace

bool emit_integer(Writer& w, const Insn& i) {
    const bool wide = i.bits(31, 31);
    const uint32_t d = i.bits(4, 0), n = i.bits(9, 5), m = i.bits(20, 16), a = i.bits(14, 10);
    const uint32_t width = wide ? 64 : 32;
    switch (i.op()) {
        case A64Op::ADR: case A64Op::ADRP: w.set(true, d, w.image_address(i.target())); return true;

        case A64Op::ADD_imm: case A64Op::SUB_imm:
            w.set_sp(wide, d, fmt::format("{} {} {}", w.r_sp(wide, n), i.is(A64Op::ADD_imm) ? "+" : "-", number(wide, uint64_t(i.bits(21, 10)) << (12 * i.bits(23, 22)))));
            return true;
        case A64Op::ADDS_imm: case A64Op::SUBS_imm:
            w.set(wide, d, fmt::format("a64_{}<{}>(c, {}, {})", i.is(A64Op::ADDS_imm) ? "adds" : "subs", type(wide), w.r_sp(wide, n), number(wide, uint64_t(i.bits(21, 10)) << (12 * i.bits(23, 22)))));
            return true;

        case A64Op::AND_imm: case A64Op::ORR_imm: case A64Op::EOR_imm: case A64Op::ANDS_imm: {
            uint64_t v;
            if (!bitmask(i.bits(22, 22), i.bits(21, 16), i.bits(15, 10), wide, v)) return false;
            if (i.is(A64Op::ANDS_imm)) w.set(wide, d, fmt::format("a64_ands<{}>(c, {}, {})", type(wide), w.r(wide, n), number(wide, v)));
            else w.set_sp(wide, d, fmt::format("{} {} {}", w.r(wide, n), i.is(A64Op::AND_imm) ? "&" : i.is(A64Op::ORR_imm) ? "|" : "^", number(wide, v)));
            return true;
        }
        case A64Op::MOVN: w.set(wide, d, number(wide, ~(uint64_t(i.bits(20, 5)) << (16 * i.bits(22, 21))))); return true;
        case A64Op::MOVZ: w.set(wide, d, number(wide, uint64_t(i.bits(20, 5)) << (16 * i.bits(22, 21)))); return true;
        case A64Op::MOVK: {
            const uint32_t shift = 16 * i.bits(22, 21);
            w.set(wide, d, fmt::format("({} & {}) | {}", w.r(wide, d), number(wide, ~(uint64_t(0xFFFF) << shift)), number(wide, uint64_t(i.bits(20, 5)) << shift)));
            return true;
        }
        case A64Op::SBFM: case A64Op::UBFM: case A64Op::BFM: case A64Op::ASR_1: case A64Op::ASR_2: case A64Op::SXTB_1: case A64Op::SXTB_2: case A64Op::SXTH_1: case A64Op::SXTH_2: case A64Op::SXTW: {
            const uint32_t r = i.bits(21, 16), s = i.bits(15, 10);
            const bool is_signed = !i.is(A64Op::UBFM) && !i.is(A64Op::BFM);
            // s >= r: the field [s : r] goes to the bottom. Otherwise the low s + 1 bits go up to width - r
            const uint32_t bits = s >= r ? s - r + 1 : s + 1, to = s >= r ? 0 : width - r;
            if (i.is(A64Op::BFM)) {
                const uint64_t mask = (bits == 64 ? ~uint64_t(0) : (uint64_t(1) << bits) - 1) << to;
                const std::string moved = s >= r ? fmt::format("({} >> {})", w.r(wide, n), r) : fmt::format("({} << {})", w.r(wide, n), to);
                w.set(wide, d, fmt::format("({} & {}) | ({} & {})", w.r(wide, d), number(wide, ~mask), moved, number(wide, mask)));
                return true;
            }
            const uint32_t up = width - 1 - s, down = width - bits - to;
            const std::string top = fmt::format("({} << {})", w.r(wide, n), up);                    // the field at the top of the register, then down to its place
            const uint32_t right = down;
            w.set(wide, d, is_signed ? fmt::format("{}({}({}) >> {})", type(wide), signed_type(wide), top, right) : fmt::format("{} >> {}", top, right));
            return true;
        }
        case A64Op::EXTR:
            if (const uint32_t s = i.bits(15, 10); s) w.set(wide, d, fmt::format("({} >> {}) | ({} << {})", w.r(wide, m), s, w.r(wide, n), width - s));
            else w.set(wide, d, w.r(wide, m));
            return true;

        case A64Op::AND_shift: case A64Op::BIC_shift: case A64Op::ORR_shift: case A64Op::ORN_shift: case A64Op::EOR_shift: case A64Op::EON: case A64Op::ANDS_shift: case A64Op::BICS: {
            const std::string b = (i.bits(21, 21) ? "~" : "") + w.shifted(wide, m, i.bits(23, 22), i.bits(15, 10));
            const uint32_t which = i.bits(30, 29);
            if (which == 3) w.set(wide, d, fmt::format("a64_ands<{}>(c, {}, {})", type(wide), w.r(wide, n), b));
            else if (which == 1 && n == 31) w.set(wide, d, b);                                     // mov, mvn
            else w.set(wide, d, fmt::format("{} {} {}", w.r(wide, n), which == 0 ? "&" : which == 1 ? "|" : "^", b));
            return true;
        }
        case A64Op::ADD_shift: case A64Op::SUB_shift:
            w.set(wide, d, fmt::format("{} {} {}", w.r(wide, n), i.is(A64Op::ADD_shift) ? "+" : "-", w.shifted(wide, m, i.bits(23, 22), i.bits(15, 10))));
            return true;
        case A64Op::ADDS_shift: case A64Op::SUBS_shift:
            w.set(wide, d, fmt::format("a64_{}<{}>(c, {}, {})", i.is(A64Op::ADDS_shift) ? "adds" : "subs", type(wide), w.r(wide, n), w.shifted(wide, m, i.bits(23, 22), i.bits(15, 10))));
            return true;
        case A64Op::ADD_ext: case A64Op::SUB_ext: {
            const std::string b = w.extended(m, i.bits(15, 13), i.bits(12, 10));
            w.set_sp(wide, d, fmt::format("{} {} {}", w.r_sp(wide, n), i.is(A64Op::ADD_ext) ? "+" : "-", b));
            return true;
        }
        case A64Op::ADDS_ext: case A64Op::SUBS_ext:
            w.set(wide, d, fmt::format("a64_{}<{}>(c, {}, {}({}))", i.is(A64Op::ADDS_ext) ? "adds" : "subs", type(wide), w.r_sp(wide, n), type(wide), w.extended(m, i.bits(15, 13), i.bits(12, 10))));
            return true;
        case A64Op::ADC: w.set(wide, d, fmt::format("{} + {} + c.c", w.r(wide, n), w.r(wide, m))); return true;
        case A64Op::SBC: w.set(wide, d, fmt::format("{} + ~{} + c.c", w.r(wide, n), w.r(wide, m))); return true;
        case A64Op::ADCS: w.set(wide, d, fmt::format("a64_adds<{}>(c, {}, {}, c.c)", type(wide), w.r(wide, n), w.r(wide, m))); return true;
        case A64Op::SBCS: w.set(wide, d, fmt::format("a64_adds<{}>(c, {}, ~{}, c.c)", type(wide), w.r(wide, n), w.r(wide, m))); return true;

        case A64Op::CCMN_reg: case A64Op::CCMP_reg: case A64Op::CCMN_imm: case A64Op::CCMP_imm: {
            const bool adds = i.is(A64Op::CCMN_reg) || i.is(A64Op::CCMN_imm);
            const std::string b = i.is(A64Op::CCMN_reg) || i.is(A64Op::CCMP_reg) ? w.r(wide, m) : number(wide, m);
            w.line("if ({}) a64_{}<{}>(c, {}, {});", w.condition(i.bits(15, 12)), adds ? "adds" : "subs", type(wide), w.r(wide, n), b);
            w.line("else a64_set_flags(c, {});", i.bits(3, 0));
            return true;
        }
        case A64Op::CSEL: w.set(wide, d, fmt::format("{} ? {} : {}", w.condition(i.bits(15, 12)), w.r(wide, n), w.r(wide, m))); return true;
        case A64Op::CSINC: w.set(wide, d, fmt::format("{} ? {} : {}({} + 1)", w.condition(i.bits(15, 12)), w.r(wide, n), type(wide), w.r(wide, m))); return true;
        case A64Op::CSINV: w.set(wide, d, fmt::format("{} ? {} : {}(~{})", w.condition(i.bits(15, 12)), w.r(wide, n), type(wide), w.r(wide, m))); return true;
        case A64Op::CSNEG: w.set(wide, d, fmt::format("{} ? {} : {}(0 - {})", w.condition(i.bits(15, 12)), w.r(wide, n), type(wide), w.r(wide, m))); return true;

        case A64Op::MADD: w.set(wide, d, fmt::format("{} + {} * {}", w.r(wide, a), w.r(wide, n), w.r(wide, m))); return true;
        case A64Op::MSUB: w.set(wide, d, fmt::format("{} - {} * {}", w.r(wide, a), w.r(wide, n), w.r(wide, m))); return true;
        case A64Op::SMADDL: case A64Op::SMSUBL:
            w.set(true, d, fmt::format("{} {} uint64_t(int64_t(int32_t({})) * int32_t({}))", w.x(a), i.is(A64Op::SMADDL) ? "+" : "-", w.w(n), w.w(m)));
            return true;
        case A64Op::UMADDL: case A64Op::UMSUBL: w.set(true, d, fmt::format("{} {} uint64_t({}) * {}", w.x(a), i.is(A64Op::UMADDL) ? "+" : "-", w.w(n), w.w(m))); return true;
        case A64Op::SMULH: w.set(true, d, fmt::format("a64_smulh({}, {})", w.x(n), w.x(m))); return true;
        case A64Op::UMULH: w.set(true, d, fmt::format("a64_umulh({}, {})", w.x(n), w.x(m))); return true;
        case A64Op::UDIV: w.set(wide, d, fmt::format("a64_udiv({}, {})", w.r(wide, n), w.r(wide, m))); return true;
        case A64Op::SDIV: w.set(wide, d, fmt::format("a64_sdiv({}, {})", w.r(wide, n), w.r(wide, m))); return true;
        case A64Op::LSLV: w.set(wide, d, fmt::format("{} << ({} & {})", w.r(wide, n), w.r(wide, m), width - 1)); return true;
        case A64Op::LSRV: w.set(wide, d, fmt::format("{} >> ({} & {})", w.r(wide, n), w.r(wide, m), width - 1)); return true;
        case A64Op::ASRV: w.set(wide, d, fmt::format("{}({}({}) >> ({} & {}))", type(wide), signed_type(wide), w.r(wide, n), w.r(wide, m), width - 1)); return true;
        case A64Op::RORV: w.set(wide, d, fmt::format("a64_ror({}, uint32_t({}))", w.r(wide, n), w.r(wide, m))); return true;
        case A64Op::CLZ_int: w.set(wide, d, fmt::format("a64_clz({})", w.r(wide, n))); return true;
        case A64Op::REV:
            w.set(wide, d, wide ? fmt::format("__builtin_bswap64({})", w.x(n)) : fmt::format("__builtin_bswap32({})", w.w(n)));
            return true;
        default: return false;                                                                  // cls, rbit, rev16, rev32, crc32: the package arm-a64-integer
    }
}

}  // namespace nue::legacy::arm::tool::a64
