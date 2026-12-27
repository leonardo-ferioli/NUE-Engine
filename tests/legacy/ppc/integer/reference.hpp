// What the integer instructions do, written from the definitions of the PowerPC architecture: additions bit by bit, products by shifting and adding, masks one bit
// at a time. It is slow and has no trick in it, and it shares nothing with the recompiler but the decoder, so an error in one of the two shows.
//
// Where the architecture leaves a result open, the one of the processors is here, with a note where it comes from.
#pragma once
#include "isa/isa.hpp"

#include <cstdint>

namespace nue::legacy::ppc::test {

struct Registers {
    uint64_t r[32] = {};
    uint32_t cr = 0, xer = 0;                                           // as mfcr and mfxer show them
    uint64_t lr = 0, ctr = 0;
};
inline constexpr uint32_t kSo = 0x80000000u, kOv = 0x40000000u, kCa = 0x20000000u;

// ---- numbers
inline uint64_t ones(uint32_t width) { return width >= 64 ? ~uint64_t(0) : (uint64_t(1) << width) - 1; }
inline bool top_bit(uint64_t v, uint32_t width) { return v >> (width - 1) & 1; }
inline uint64_t extended(uint64_t v, uint32_t width) { return top_bit(v, width) ? v | ~ones(width) : v & ones(width); }

struct Sum { uint64_t value = 0; bool carry = false, overflow = false; };
inline Sum add_bits(uint64_t a, uint64_t b, bool carry, uint32_t width) {
    Sum s;
    bool into_top = false;
    for (uint32_t k = 0; k < width; ++k) {
        const uint32_t n = uint32_t(a >> k & 1) + uint32_t(b >> k & 1) + uint32_t(carry);
        s.value |= uint64_t(n & 1) << k;
        into_top = carry;
        carry = n > 1;
    }
    s.carry = carry;
    s.overflow = carry != into_top;
    return s;
}

struct Product { uint64_t high = 0, low = 0; };
inline Product multiply(uint64_t a, uint64_t b) {
    Product p;
    for (int k = 63; k >= 0; --k) {
        p.high = p.high << 1 | p.low >> 63;
        p.low <<= 1;
        if (!(b >> k & 1)) continue;
        const uint64_t before = p.low;
        p.low += a;
        if (p.low < before) ++p.high;
    }
    return p;
}
inline uint64_t size_of_number(uint64_t v) { return v >> 63 ? 0 - v : v; }
inline Product multiply_signed(uint64_t a, uint64_t b) {
    Product p = multiply(size_of_number(a), size_of_number(b));
    if ((a ^ b) >> 63) {
        p.low = ~p.low + 1;
        p.high = ~p.high + (p.low == 0 ? 1 : 0);
    }
    return p;
}
inline uint64_t divide(uint64_t a, uint64_t b) {                        // b is not 0
    uint64_t quotient = 0, rest = 0;
    for (int k = 63; k >= 0; --k) {
        const bool out = rest >> 63;
        rest = rest << 1 | (a >> k & 1);
        if (out || rest >= b) { rest -= b; quotient |= uint64_t(1) << k; }
    }
    return quotient;
}
// Less, equal or greater: the first bit from the top that differs decides, the other way round for the sign.
inline int order(uint64_t a, uint64_t b, uint32_t width, bool is_signed) {
    for (uint32_t k = width; k-- > 0;) {
        const bool x = a >> k & 1, y = b >> k & 1;
        if (x != y) return (is_signed && k == width - 1) == x ? -1 : 1;
    }
    return 0;
}
inline uint64_t rotate_left(uint64_t v, uint32_t n) { while (n-- > 0) v = v << 1 | v >> 63; return v; }
inline uint64_t mask_bits(uint32_t first, uint32_t last) {              // bits first ... last of 64, 0 the most significant; it goes round
    uint64_t m = 0;
    for (uint32_t k = first;; k = (k + 1) & 63) { m |= uint64_t(1) << (63 - k); if (k == last) return m; }
}

// ---- the processor
class Model {
public:
    Model(Registers& registers, bool wide) : g(registers), width(wide ? 64 : 32) {}

    // false: not an integer, compare, condition register, rotate or shift instruction.
    bool run(const tool::Insn& i) {
        using tool::Op;
        const uint32_t d = i.bits(6, 11), a = i.bits(11, 16), b = i.bits(16, 21);
        const uint64_t ra = g.r[a], rb = g.r[b], rs = g.r[d];
        const uint64_t simm = extended(i.word & 0xFFFF, 16), uimm = i.word & 0xFFFF;
        const bool oe = i.word >> 10 & 1, rc = i.word & 1, ca = g.xer & kCa;
        switch (i.op) {
            // ---- add and subtract
            case Op::addi: g.r[d] = (a ? ra : 0) + simm; return true;
            case Op::addis: g.r[d] = (a ? ra : 0) + (simm << 16); return true;
            case Op::add: return sum(d, ra, rb, false, false, oe, rc);
            case Op::addc: return sum(d, ra, rb, false, true, oe, rc);
            case Op::adde: return sum(d, ra, rb, ca, true, oe, rc);
            case Op::addme: return sum(d, ra, ~uint64_t(0), ca, true, oe, rc);
            case Op::addze: return sum(d, ra, 0, ca, true, oe, rc);
            case Op::addic: return sum(d, ra, simm, false, true, false, false);
            case Op::addic_rc: return sum(d, ra, simm, false, true, false, true);
            case Op::subf: return sum(d, ~ra, rb, true, false, oe, rc);
            case Op::subfc: return sum(d, ~ra, rb, true, true, oe, rc);
            case Op::subfe: return sum(d, ~ra, rb, ca, true, oe, rc);
            case Op::subfme: return sum(d, ~ra, ~uint64_t(0), ca, true, oe, rc);
            case Op::subfze: return sum(d, ~ra, 0, ca, true, oe, rc);
            case Op::subfic: return sum(d, ~ra, simm, true, true, false, false);
            case Op::neg: return sum(d, ~ra, 0, true, false, oe, rc);

            // ---- multiply and divide
            case Op::mulli: g.r[d] = multiply(ra, simm).low; return true;
            case Op::mullw: {
                const uint64_t p = multiply_signed(extended(ra, 32), extended(rb, 32)).low;
                return result(d, p, oe, p != extended(p, 32), rc);
            }
            case Op::mulld: {
                const Product p = multiply_signed(ra, rb);
                return result(d, p.low, oe, p.high != (p.low >> 63 ? ~uint64_t(0) : 0), rc);
            }
            case Op::mulhw:                                             // the upper half is open; a Cell extends the sign (Andrew Church's cell-ppu.s, mulhw)
                return result(d, extended(multiply_signed(extended(ra, 32), extended(rb, 32)).low >> 32, 32), false, false, rc);
            case Op::mulhwu: return result(d, multiply(ra & ones(32), rb & ones(32)).low >> 32, false, false, rc);
            case Op::mulhd: return result(d, multiply_signed(ra, rb).high, false, false, rc);
            case Op::mulhdu: return result(d, multiply(ra, rb).high, false, false, rc);
            case Op::divw: return quotient(d, extended(ra, 32), extended(rb, 32), 32, true, oe, rc);
            case Op::divwu: return quotient(d, ra & ones(32), rb & ones(32), 32, false, oe, rc);
            case Op::divd: return quotient(d, ra, rb, 64, true, oe, rc);
            case Op::divdu: return quotient(d, ra, rb, 64, false, oe, rc);

            // ---- logic: from rS (bits 6 to 10) to rA
            case Op::and_: return result(a, rs & rb, false, false, rc);
            case Op::andc: return result(a, rs & ~rb, false, false, rc);
            case Op::or_: return result(a, rs | rb, false, false, rc);
            case Op::orc: return result(a, rs | ~rb, false, false, rc);
            case Op::xor_: return result(a, rs ^ rb, false, false, rc);
            case Op::nand: return result(a, ~(rs & rb), false, false, rc);
            case Op::nor: return result(a, ~(rs | rb), false, false, rc);
            case Op::eqv: return result(a, ~(rs ^ rb), false, false, rc);
            case Op::andi_rc: return result(a, rs & uimm, false, false, true);
            case Op::andis_rc: return result(a, rs & uimm << 16, false, false, true);
            case Op::ori: return result(a, rs | uimm, false, false, false);
            case Op::oris: return result(a, rs | uimm << 16, false, false, false);
            case Op::xori: return result(a, rs ^ uimm, false, false, false);
            case Op::xoris: return result(a, rs ^ uimm << 16, false, false, false);
            case Op::extsb: return result(a, extended(rs, 8), false, false, rc);
            case Op::extsh: return result(a, extended(rs, 16), false, false, rc);
            case Op::extsw: return result(a, extended(rs, 32), false, false, rc);
            case Op::cntlzw: return result(a, leading_zeros(rs, 32), false, false, rc);
            case Op::cntlzd: return result(a, leading_zeros(rs, 64), false, false, rc);

            // ---- compare
            case Op::cmp: return compare(i, ra, rb, true);
            case Op::cmpi: return compare(i, ra, simm, true);
            case Op::cmpl: return compare(i, ra, rb, false);
            case Op::cmpli: return compare(i, ra, uimm, false);

            // ---- condition register
            case Op::crand: return cr_bit(d, bit(a) && bit(b));
            case Op::crandc: return cr_bit(d, bit(a) && !bit(b));
            case Op::creqv: return cr_bit(d, bit(a) == bit(b));
            case Op::crnand: return cr_bit(d, !(bit(a) && bit(b)));
            case Op::crnor: return cr_bit(d, !(bit(a) || bit(b)));
            case Op::cror: return cr_bit(d, bit(a) || bit(b));
            case Op::crorc: return cr_bit(d, bit(a) || !bit(b));
            case Op::crxor: return cr_bit(d, bit(a) != bit(b));
            case Op::mcrf: set_field(i.bits(6, 9), g.cr >> (28 - 4 * i.bits(11, 14)) & 15); return true;
            case Op::mcrxr: set_field(i.bits(6, 9), g.xer >> 28); g.xer &= 0x0FFFFFFFu; return true;
            case Op::mfcr: g.r[d] = g.cr; return true;
            case Op::mfocrf: g.r[d] = g.cr & fields(i.bits(12, 20)); return true;       // outside its field the architecture says nothing: 0
            case Op::mtcrf:
            case Op::mtocrf: { const uint32_t m = fields(i.bits(12, 20)); g.cr = (g.cr & ~m) | (uint32_t(rs) & m); return true; }

            // ---- rotate: of a word, on a register that holds it twice
            case Op::rlwinm: return result(a, rotate_left(twice(rs), b) & word_mask(i), false, false, rc);
            case Op::rlwnm: return result(a, rotate_left(twice(rs), uint32_t(rb & 31)) & word_mask(i), false, false, rc);
            case Op::rlwimi: return result(a, insert(ra, rotate_left(twice(rs), b), word_mask(i)), false, false, rc);
            case Op::rldicl: return result(a, rotate_left(rs, long_sh(i)) & mask_bits(long_mb(i), 63), false, false, rc);
            case Op::rldicr: return result(a, rotate_left(rs, long_sh(i)) & mask_bits(0, long_mb(i)), false, false, rc);
            case Op::rldic: return result(a, rotate_left(rs, long_sh(i)) & mask_bits(long_mb(i), 63 - long_sh(i)), false, false, rc);
            case Op::rldimi: return result(a, insert(ra, rotate_left(rs, long_sh(i)), mask_bits(long_mb(i), 63 - long_sh(i))), false, false, rc);
            case Op::rldcl: return result(a, rotate_left(rs, uint32_t(rb & 63)) & mask_bits(long_mb(i), 63), false, false, rc);
            case Op::rldcr: return result(a, rotate_left(rs, uint32_t(rb & 63)) & mask_bits(0, long_mb(i)), false, false, rc);

            // ---- shift, one place after the other
            case Op::slw: return result(a, left(rs, uint32_t(rb & 63), 32), false, false, rc);
            case Op::srw: return result(a, right(rs, uint32_t(rb & 63), 32), false, false, rc);
            case Op::sld: return result(a, left(rs, uint32_t(rb & 127), 64), false, false, rc);
            case Op::srd: return result(a, right(rs, uint32_t(rb & 127), 64), false, false, rc);
            case Op::sraw: return right_with_sign(a, rs, uint32_t(rb & 63), 32, rc);
            case Op::srawi: return right_with_sign(a, rs, b, 32, rc);
            case Op::srad: return right_with_sign(a, rs, uint32_t(rb & 127), 64, rc);
            case Op::sradi: return right_with_sign(a, rs, long_sh(i), 64, rc);
            default: return false;
        }
    }

private:
    Registers& g;
    uint32_t width;                                                     // of the mode: what record forms, carries and overflow look at

    void set_field(uint32_t n, uint32_t bits) { const uint32_t shift = 28 - 4 * n; g.cr = (g.cr & ~(15u << shift)) | bits << shift; }
    void set_ca(bool v) { g.xer = v ? g.xer | kCa : g.xer & ~kCa; }
    void set_ov(bool v) { g.xer = v ? g.xer | kOv | kSo : g.xer & ~kOv; }
    bool bit(uint32_t n) const { return g.cr >> (31 - n) & 1; }
    bool cr_bit(uint32_t n, bool v) { const uint32_t m = 1u << (31 - n); g.cr = v ? g.cr | m : g.cr & ~m; return true; }
    static uint32_t fields(uint32_t mask) { uint32_t m = 0; for (uint32_t n = 0; n < 8; ++n) if (mask & (0x80u >> n)) m |= 0xF0000000u >> 4 * n; return m; }

    bool result(uint32_t to, uint64_t v, bool with_overflow, bool overflow, bool record) {
        g.r[to] = v;
        if (with_overflow) set_ov(overflow);
        if (record) set_field(0, ((v & ones(width)) == 0 ? 2 : top_bit(v, width) ? 8 : 4) | (g.xer & kSo ? 1 : 0));
        return true;
    }
    bool sum(uint32_t to, uint64_t x, uint64_t y, bool carry, bool carries, bool with_overflow, bool record) {
        const Sum s = add_bits(x, y, carry, width);
        if (carries) set_ca(s.carry);
        return result(to, s.value, with_overflow, s.overflow, record);
    }
    // Without a result: -1 or 0 by the sign of the dividend on the 750 family (Dolphin and decaf-emu, from the hardware); 0 on the Cell, as RPCS3 has it.
    bool quotient(uint32_t to, uint64_t x, uint64_t y, uint32_t bits, bool is_signed, bool with_overflow, bool record) {
        const bool none = y == 0 || (is_signed && x == extended(uint64_t(1) << (bits - 1), bits) && y == ~uint64_t(0));
        uint64_t v;
        if (none) v = width == 32 && is_signed && x >> 63 ? ~uint64_t(0) : 0;
        else if (!is_signed) v = divide(x, y);
        else { v = divide(size_of_number(x), size_of_number(y)); if ((x ^ y) >> 63) v = 0 - v; }
        return result(to, v & ones(bits), with_overflow, none, record);
    }
    bool compare(const tool::Insn& i, uint64_t x, uint64_t y, bool is_signed) {
        const int o = order(x, y, width == 64 && i.bits(10, 11) ? 64 : 32, is_signed);
        set_field(i.bits(6, 9), (o < 0 ? 8 : o > 0 ? 4 : 2) | (g.xer & kSo ? 1 : 0));
        return true;
    }
    static uint64_t leading_zeros(uint64_t v, uint32_t bits) { uint64_t n = 0; while (n < bits && !(v >> (bits - 1 - n) & 1)) ++n; return n; }

    static uint64_t twice(uint64_t v) { return v << 32 | (v & ones(32)); }
    static uint64_t word_mask(const tool::Insn& i) { return mask_bits(i.bits(21, 26) + 32, i.bits(26, 31) + 32); }
    static uint64_t insert(uint64_t old, uint64_t v, uint64_t m) { return (old & ~m) | (v & m); }
    static uint32_t long_sh(const tool::Insn& i) { return i.bits(30, 31) << 5 | i.bits(16, 21); }
    static uint32_t long_mb(const tool::Insn& i) { return i.bits(26, 27) << 5 | i.bits(21, 26); }

    static uint64_t left(uint64_t v, uint32_t n, uint32_t bits) { v &= ones(bits); while (n-- > 0) v = v << 1 & ones(bits); return v; }
    static uint64_t right(uint64_t v, uint32_t n, uint32_t bits) { v &= ones(bits); while (n-- > 0) v >>= 1; return v; }
    bool right_with_sign(uint32_t to, uint64_t v, uint32_t n, uint32_t bits, bool record) {
        v = extended(v, bits);
        const bool negative = v >> 63;
        bool lost = false;
        while (n-- > 0) { lost |= v & 1; v = v >> 1 | (negative ? uint64_t(1) << 63 : 0); }
        set_ca(negative && lost);
        return result(to, v, false, false, record);
    }
};

}  // namespace nue::legacy::ppc::test
