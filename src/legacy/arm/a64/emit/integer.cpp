// Data processing on general registers: immediates, shifted and extended registers, flags, bit fields, multiplication, division, bits and bytes, crc32.
#include "a64/emit/writer.hpp"

namespace nue::legacy::arm::tool::a64 {
namespace {

std::string number(bool wide, uint64_t v) { return wide ? fmt::format("0x{:X}ull", v) : fmt::format("0x{:X}u", uint32_t(v)); }
const char* type(bool wide) { return wide ? "uint64_t" : "uint32_t"; }
const char* signed_type(bool wide) { return wide ? "int64_t" : "int32_t"; }

// adds, subs with the flags; and the same without, where both operands may be known.
void add(Writer& w, bool wide, uint32_t d, const std::string& a, const std::string& b, bool minus, bool flags) {
    if (flags) w.set(wide, d, fmt::format("a64_{}<{}>(c, {}, {})", minus ? "subs" : "adds", type(wide), a, b));
    else w.set_sp(wide, d, fmt::format("{} {} {}", a, minus ? "-" : "+", b));                     // the caller has looked at d = 31
}

// sbfm, bfm, ubfm: every shift by a number, sxtb, ubfx, bfi and their relatives. s >= r: the bits s to r go to the bottom. s < r: the low s + 1 bits go up to width - r.
void bit_field(Writer& w, const Insn& i, bool wide) {
    const uint32_t d = i.bits(4, 0), n = i.bits(9, 5), r = i.bits(21, 16), s = i.bits(15, 10), width = wide ? 64 : 32, opc = i.bits(30, 29);
    const uint32_t bits = s >= r ? s - r + 1 : s + 1, to = s >= r ? 0 : width - r;
    if (opc == 1) {                                                                               // the rest of Rd stays
        const uint64_t mask = (bits == 64 ? ~uint64_t(0) : (uint64_t(1) << bits) - 1) << to;
        const std::string moved = s >= r ? (r ? fmt::format("{} >> {}", w.r(wide, n), r) : w.r(wide, n)) : fmt::format("{} << {}", w.r(wide, n), to);
        w.set(wide, d, fmt::format("({} & {}) | (({}) & {})", w.r(wide, d), number(wide, ~mask), moved, number(wide, mask)));
        return;
    }
    const uint32_t up = width - 1 - s, down = width - bits - to;                                  // to the top of the register, then down to its place
    const std::string top = up ? fmt::format("({} << {})", w.r(wide, n), up) : w.r(wide, n);
    if (!down) w.set(wide, d, top);                                                               // lsl
    else if (opc == 0) w.set(wide, d, fmt::format("{}({}({}) >> {})", type(wide), signed_type(wide), top, down));
    else w.set(wide, d, fmt::format("{} >> {}", top, down));
}

}  // namespace

bool emit_integer(Writer& w, const Insn& i) {
    const bool wide = i.bits(31, 31);
    const uint32_t d = i.bits(4, 0), n = i.bits(9, 5), m = i.bits(20, 16), a = i.bits(14, 10);
    const uint32_t width = wide ? 64 : 32;
    const auto conditional = [&](const char* otherwise) {
        w.set(wide, d, fmt::format("{} ? {} : {}({})", w.condition(i.bits(15, 12)), w.r(wide, n), type(wide), fmt::format(fmt::runtime(otherwise), w.r(wide, m))));
    };
    const auto binary = [&](const char* format) { w.set(wide, d, fmt::format(fmt::runtime(format), w.r(wide, n), w.r(wide, m))); };
    const auto unary = [&](const char* function) { w.set(wide, d, fmt::format("{}({})", function, w.r(wide, n))); };
    switch (i.op()) {
        case A64Op::ADR: case A64Op::ADRP: w.set(true, d, Known{Known::Place, uint64_t(i.target())}); return true;

        // ---- immediates. Here 31 is sp, except as the destination of the forms that set flags
        case A64Op::ADD_imm: case A64Op::SUB_imm: case A64Op::ADDS_imm: case A64Op::SUBS_imm: {
            const bool minus = i.bits(30, 30), flags = i.bits(29, 29);
            const uint64_t v = uint64_t(i.bits(21, 10)) << (12 * i.bits(22, 22));
            const Known sum = wide && !flags ? Writer::sum(w.known[n], {Known::Number, v}, minus) : Known{};
            if (sum.kind != Known::Nothing) w.set_sp(true, d, sum);
            else if (!flags && !v) w.set_sp(wide, d, w.r_sp(wide, n));                            // mov to and from sp
            else if (flags && d == 31) w.line("a64_{}<{}>(c, {}, {});", minus ? "subs" : "adds", type(wide), w.r_sp(wide, n), number(wide, v));                 // cmp, cmn
            else add(w, wide, d, w.r_sp(wide, n), number(wide, v), minus, flags);
            return true;
        }
        case A64Op::AND_imm: case A64Op::ORR_imm: case A64Op::EOR_imm: case A64Op::ANDS_imm: {
            uint64_t v;
            if (!logical_immediate(i.word, v)) return false;
            if (i.is(A64Op::ANDS_imm)) w.set(wide, d, fmt::format("a64_ands<{}>(c, {}, {})", type(wide), w.r(wide, n), number(wide, v)));
            else if (i.is(A64Op::ORR_imm) && n == 31) w.set_sp(wide, d, Known{Known::Number, v});  // mov
            else w.set_sp(wide, d, fmt::format("{} {} {}", w.r(wide, n), i.is(A64Op::AND_imm) ? "&" : i.is(A64Op::ORR_imm) ? "|" : "^", number(wide, v)));
            return true;
        }
        case A64Op::MOVN: w.set(wide, d, Known{Known::Number, ~(uint64_t(i.bits(20, 5)) << (16 * i.bits(22, 21)))}); return true;
        case A64Op::MOVZ: w.set(wide, d, Known{Known::Number, uint64_t(i.bits(20, 5)) << (16 * i.bits(22, 21))}); return true;
        case A64Op::MOVK: {
            const uint32_t shift = 16 * i.bits(22, 21);
            const uint64_t keep = ~(uint64_t(0xFFFF) << shift), v = uint64_t(i.bits(20, 5)) << shift;
            if (const Known was = w.value(d); was.kind == Known::Number) w.set(wide, d, Known{Known::Number, (was.value & keep) | v});
            else w.set(wide, d, fmt::format("({} & {}) | {}", w.r(wide, d), number(wide, keep), number(wide, v)));
            return true;
        }
        case A64Op::SBFM: case A64Op::UBFM: case A64Op::BFM: case A64Op::ASR_1: case A64Op::ASR_2: case A64Op::SXTB_1: case A64Op::SXTB_2: case A64Op::SXTH_1: case A64Op::SXTH_2:
        case A64Op::SXTW: bit_field(w, i, wide); return true;
        case A64Op::EXTR:
            if (const uint32_t s = i.bits(15, 10); s) w.set(wide, d, fmt::format("({} >> {}) | ({} << {})", w.r(wide, m), s, w.r(wide, n), width - s));
            else w.set(wide, d, w.r(wide, m));
            return true;

        // ---- shifted registers. 31 is zero
        case A64Op::AND_shift: case A64Op::BIC_shift: case A64Op::ORR_shift: case A64Op::ORN_shift: case A64Op::EOR_shift: case A64Op::EON: case A64Op::ANDS_shift: case A64Op::BICS: {
            const bool invert = i.bits(21, 21);
            const uint32_t which = i.bits(30, 29);
            const std::string b = (invert ? "~" : "") + w.shifted(wide, m, i.bits(23, 22), i.bits(15, 10));
            if (which == 3) w.set(wide, d, fmt::format("a64_ands<{}>(c, {}, {})", type(wide), w.r(wide, n), b));
            else if (which == 1 && n == 31) {                                                      // mov, mvn
                const Known same = !invert && !i.bits(15, 10) ? w.value(m) : Known{};
                if (same.kind == Known::Number || (wide && same.kind == Known::Place)) w.set(wide, d, same);
                else w.set(wide, d, b);
            } else w.set(wide, d, fmt::format("{} {} {}", w.r(wide, n), which == 0 ? "&" : which == 1 ? "|" : "^", b));
            return true;
        }
        case A64Op::ADD_shift: case A64Op::SUB_shift: case A64Op::ADDS_shift: case A64Op::SUBS_shift: {
            const bool minus = i.bits(30, 30), flags = i.bits(29, 29);
            const Known sum = wide && !flags && !i.bits(15, 10) ? Writer::sum(w.value(n), w.value(m), minus) : Known{};
            const std::string x = w.r(wide, n), y = w.shifted(wide, m, i.bits(23, 22), i.bits(15, 10));
            if (sum.kind != Known::Nothing) w.set(true, d, sum);
            else if (d != 31) add(w, wide, d, x, y, minus, flags);
            else if (flags) w.line("a64_{}<{}>(c, {}, {});", minus ? "subs" : "adds", type(wide), x, y);          // cmp, cmn
            return true;
        }
        // ---- extended registers. 31 is sp as the first operand, and as the destination of the forms without flags
        case A64Op::ADD_ext: case A64Op::SUB_ext: case A64Op::ADDS_ext: case A64Op::SUBS_ext: {
            const bool minus = i.bits(30, 30), flags = i.bits(29, 29);
            const std::string y = w.extended(m, i.bits(15, 13), i.bits(12, 10));
            if (!flags) add(w, wide, d, w.r_sp(wide, n), y, minus, false);
            else w.set(wide, d, fmt::format("a64_{}<{}>(c, {}, {}({}))", minus ? "subs" : "adds", type(wide), w.r_sp(wide, n), type(wide), y));
            return true;
        }
        case A64Op::ADC: w.set(wide, d, fmt::format("{} + {} + c.c", w.r(wide, n), w.r(wide, m))); return true;
        case A64Op::SBC: w.set(wide, d, fmt::format("{} + ~{} + c.c", w.r(wide, n), w.r(wide, m))); return true;
        case A64Op::ADCS: w.set(wide, d, fmt::format("a64_adds<{}>(c, {}, {}, c.c)", type(wide), w.r(wide, n), w.r(wide, m))); return true;
        case A64Op::SBCS: w.set(wide, d, fmt::format("a64_adds<{}>(c, {}, ~{}, c.c)", type(wide), w.r(wide, n), w.r(wide, m))); return true;

        case A64Op::CCMN_reg: case A64Op::CCMP_reg: case A64Op::CCMN_imm: case A64Op::CCMP_imm: {
            const std::string b = i.bits(11, 11) ? number(wide, m) : w.r(wide, m);
            w.line("if ({}) a64_{}<{}>(c, {}, {});", w.condition(i.bits(15, 12)), i.bits(30, 30) ? "subs" : "adds", type(wide), w.r(wide, n), b);
            w.line("else a64_set_flags(c, {});", i.bits(3, 0));
            return true;
        }
        case A64Op::CSEL: conditional("{}"); return true;
        case A64Op::CSINC: conditional("{} + 1"); return true;
        case A64Op::CSINV: conditional("~{}"); return true;
        case A64Op::CSNEG: conditional("0 - {}"); return true;

        // ---- multiplication and division
        case A64Op::MADD: w.set(wide, d, a == 31 ? fmt::format("{} * {}", w.r(wide, n), w.r(wide, m)) : fmt::format("{} + {} * {}", w.r(wide, a), w.r(wide, n), w.r(wide, m))); return true;
        case A64Op::MSUB: w.set(wide, d, fmt::format("{} - {} * {}", w.r(wide, a), w.r(wide, n), w.r(wide, m))); return true;
        case A64Op::SMADDL: case A64Op::SMSUBL:
            w.set(true, d, fmt::format("{} {} uint64_t(int64_t(int32_t({})) * int32_t({}))", w.x(a), i.is(A64Op::SMADDL) ? "+" : "-", w.w(n), w.w(m)));
            return true;
        case A64Op::UMADDL: case A64Op::UMSUBL: w.set(true, d, fmt::format("{} {} uint64_t({}) * {}", w.x(a), i.is(A64Op::UMADDL) ? "+" : "-", w.w(n), w.w(m))); return true;
        case A64Op::SMULH: binary("a64_smulh({}, {})"); return true;
        case A64Op::UMULH: binary("a64_umulh({}, {})"); return true;
        case A64Op::UDIV: binary("a64_udiv({}, {})"); return true;
        case A64Op::SDIV: binary("a64_sdiv({}, {})"); return true;

        // ---- shifts by a register: by as much of it as the width has bits for
        case A64Op::LSLV: w.set(wide, d, fmt::format("{} << ({} & {})", w.r(wide, n), w.r(wide, m), width - 1)); return true;
        case A64Op::LSRV: w.set(wide, d, fmt::format("{} >> ({} & {})", w.r(wide, n), w.r(wide, m), width - 1)); return true;
        case A64Op::ASRV: w.set(wide, d, fmt::format("{}({}({}) >> ({} & {}))", type(wide), signed_type(wide), w.r(wide, n), w.r(wide, m), width - 1)); return true;
        case A64Op::RORV: w.set(wide, d, fmt::format("a64_ror({}, uint32_t({}))", w.r(wide, n), w.r(wide, m))); return true;

        // ---- bits and bytes
        case A64Op::CLZ_int: unary("a64_clz"); return true;
        case A64Op::CLS_int: unary("a64_cls"); return true;
        case A64Op::RBIT_int: unary("a64_rbit"); return true;
        case A64Op::REV: unary("a64_rev"); return true;
        case A64Op::REV16_int: unary("a64_rev16"); return true;
        case A64Op::REV32_int: unary("a64_rev32"); return true;
        case A64Op::CRC32: case A64Op::CRC32C: {                                                  // the checksum is a W register, the value as wide as the name says
            static constexpr const char* kType[] = {"uint8_t", "uint16_t", "uint32_t", "uint64_t"};
            w.set(false, d, fmt::format("a64_{}({}, {}({}))", i.is(A64Op::CRC32) ? "crc32" : "crc32c", w.w(n), kType[i.bits(11, 10)], w.x(m)));
            return true;
        }
        default: return false;
    }
}

}  // namespace nue::legacy::arm::tool::a64
