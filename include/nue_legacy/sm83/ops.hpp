// What an instruction does to the registers and flags. The interpreter and the generated code call the same functions and only differ in which one they call and how the operand arrives, so they cannot
// disagree. No function here lets time pass, but push and pop (two accesses each).
#pragma once

#include "nue_legacy/sm83/context.hpp"

namespace nue::legacy::sm83::ops {

inline uint8_t flags(bool z, bool n, bool h, bool carry) { return uint8_t((z ? kZ : 0) | (n ? kN : 0) | (h ? kH : 0) | (carry ? kC : 0)); }

// ---- 8 bits, with A
inline void add_carry(Context& c, uint8_t v, unsigned k) {
    const unsigned r = c.a + v + k;
    c.f = flags((r & 0xFF) == 0, false, (c.a & 15) + (v & 15) + k > 15, r > 0xFF);
    c.a = uint8_t(r);
}
inline uint8_t sub_carry(Context& c, uint8_t v, unsigned k) {                      // the result; A is written by the caller, or not (CP)
    const unsigned r = unsigned(c.a) - v - k;
    c.f = flags((r & 0xFF) == 0, true, (c.a & 15u) < (v & 15u) + k, c.a < v + k);
    return uint8_t(r);
}
inline void add(Context& c, uint8_t v) { add_carry(c, v, 0); }
inline void adc(Context& c, uint8_t v) { add_carry(c, v, c.f >> 4 & 1); }
inline void sub(Context& c, uint8_t v) { c.a = sub_carry(c, v, 0); }
inline void sbc(Context& c, uint8_t v) { c.a = sub_carry(c, v, c.f >> 4 & 1); }
inline void cp(Context& c, uint8_t v) { sub_carry(c, v, 0); }
inline void and_(Context& c, uint8_t v) { c.a &= v; c.f = flags(c.a == 0, false, true, false); }
inline void xor_(Context& c, uint8_t v) { c.a ^= v; c.f = flags(c.a == 0, false, false, false); }
inline void or_(Context& c, uint8_t v) { c.a |= v; c.f = flags(c.a == 0, false, false, false); }

inline uint8_t inc(Context& c, uint8_t v) { const uint8_t r = uint8_t(v + 1); c.f = uint8_t(flags(r == 0, false, (v & 15) == 15, false) | (c.f & kC)); return r; }
inline uint8_t dec(Context& c, uint8_t v) { const uint8_t r = uint8_t(v - 1); c.f = uint8_t(flags(r == 0, true, (v & 15) == 0, false) | (c.f & kC)); return r; }

inline void daa(Context& c) {
    uint8_t fix = 0;
    bool carry = (c.f & kC) != 0;
    if (!(c.f & kN)) {
        if ((c.f & kH) || (c.a & 15) > 9) fix |= 0x06;
        if (carry || c.a > 0x99) { fix |= 0x60; carry = true; }
        c.a = uint8_t(c.a + fix);
    } else {
        if (c.f & kH) fix |= 0x06;
        if (carry) fix |= 0x60;
        c.a = uint8_t(c.a - fix);
    }
    c.f = uint8_t((c.f & kN) | flags(c.a == 0, false, false, carry));
}
inline void cpl(Context& c) { c.a = uint8_t(~c.a); c.f = uint8_t((c.f & (kZ | kC)) | kN | kH); }
inline void scf(Context& c) { c.f = uint8_t((c.f & kZ) | kC); }
inline void ccf(Context& c) { c.f = uint8_t((c.f & kZ) | (~c.f & kC)); }

// ---- 16 bits
inline void add_hl(Context& c, uint16_t v) {
    const unsigned was = hl(c), r = was + v;
    c.f = uint8_t((c.f & kZ) | flags(false, false, (was & 0xFFF) + (v & 0xFFF) > 0xFFF, r > 0xFFFF));
    set_hl(c, r);
}
// SP plus a signed byte, for ADD SP,e8 and LD HL,SP+e8. The flags are those of the unsigned addition of the low bytes.
inline uint16_t add_sp(Context& c, uint8_t e) {
    c.f = flags(false, false, (c.sp & 15) + (e & 15) > 15, (c.sp & 0xFF) + e > 0xFF);
    return uint16_t(c.sp + int8_t(e));
}

// ---- rotations and shifts of the CB page. RLCA, RRCA, RLA and RRA are rlc, rrc, rl and rr of A, and then Z is 0: rotate_a
inline uint8_t shifted(Context& c, unsigned r, bool carry) { c.f = flags((r & 0xFF) == 0, false, false, carry); return uint8_t(r); }
inline uint8_t rlc(Context& c, uint8_t v) { return shifted(c, unsigned(v) << 1 | v >> 7, v >> 7); }
inline uint8_t rrc(Context& c, uint8_t v) { return shifted(c, v >> 1 | (v & 1) << 7, v & 1); }
inline uint8_t rl(Context& c, uint8_t v) { return shifted(c, unsigned(v) << 1 | (c.f >> 4 & 1), v >> 7); }
inline uint8_t rr(Context& c, uint8_t v) { return shifted(c, v >> 1 | (c.f & kC) << 3, v & 1); }
inline uint8_t sla(Context& c, uint8_t v) { return shifted(c, unsigned(v) << 1, v >> 7); }
inline uint8_t sra(Context& c, uint8_t v) { return shifted(c, v >> 1 | (v & 0x80), v & 1); }
inline uint8_t swap(Context& c, uint8_t v) { return shifted(c, v << 4 | v >> 4, false); }
inline uint8_t srl(Context& c, uint8_t v) { return shifted(c, v >> 1, v & 1); }
template <uint8_t (*Rotate)(Context&, uint8_t)> inline void rotate_a(Context& c) { c.a = Rotate(c, c.a); c.f &= uint8_t(~kZ); }
inline void bit(Context& c, unsigned n, uint8_t v) { c.f = uint8_t((c.f & kC) | flags(!(v >> n & 1), false, true, false)); }

// ---- the stack
inline void push(Context& c, uint16_t v) { write(c, --c.sp, uint8_t(v >> 8)); write(c, --c.sp, uint8_t(v)); }
inline uint16_t pop(Context& c) { const uint8_t low = read(c, c.sp++); const uint8_t high = read(c, c.sp++); return uint16_t(high << 8 | low); }
inline uint16_t af(const Context& c) { return uint16_t(c.a << 8 | c.f); }
inline void set_af(Context& c, uint16_t v) { c.a = uint8_t(v >> 8); c.f = uint8_t(v & 0xF0); }

// ---- conditions: 0 NZ, 1 Z, 2 NC, 3 C
template <unsigned Condition> inline bool when(const Context& c) { return ((c.f & (Condition & 2 ? kC : kZ)) != 0) == ((Condition & 1) != 0); }
inline bool when(const Context& c, unsigned condition) { return ((c.f & (condition & 2 ? kC : kZ)) != 0) == ((condition & 1) != 0); }

}  // namespace nue::legacy::sm83::ops
