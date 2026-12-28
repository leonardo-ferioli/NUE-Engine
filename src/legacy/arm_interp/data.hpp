// Data processing: the shifter, the 16 operations with their flags, and what happens when the result goes to pc.
#pragma once
#include "core.hpp"

namespace nue::legacy::arm::interp {

// By a register: its low byte, 0 to 255. By 0 value and carry stay.
template <int kArch, A32Memory kModel> inline uint32_t Core<kArch, kModel>::shift_by(uint32_t type, uint32_t v, uint32_t n, uint32_t& carry) {
    switch (type) {
        case 0: return a32_lsl_c(v, n, carry);
        case 1: return a32_lsr_c(v, n, carry);
        case 2: return a32_asr_c(v, n, carry);
        default: return a32_ror_c(v, n, carry);
    }
}
// Rm by a constant: bits 11 to 7 the amount, 6 and 5 the kind. An amount of 0 is none for lsl, 32 for lsr and asr, and one through the carry (rrx) for ror.
template <int kArch, A32Memory kModel> inline uint32_t Core<kArch, kModel>::shifted(uint32_t w, uint32_t& carry) const {
    const uint32_t v = reg(w & 15, 8), n = w >> 7 & 31;
    if (!(w & 0xFE0)) return v;
    switch (w >> 5 & 3) {
        case 0: return a32_lsl_c(v, n, carry);
        case 1: return a32_lsr_c(v, n ? n : 32, carry);
        case 2: return a32_asr_c(v, n ? n : 32, carry);
        default: return n ? a32_ror_c(v, n, carry) : a32_rrx_c(v, carry);
    }
}

template <int kArch, A32Memory kModel> inline uint32_t Core<kArch, kModel>::logical(uint32_t r, uint32_t carry, bool sets) {
    if (sets) {
        c.n = r >> 31;
        c.z = r == 0;
        c.c = carry;
    }
    return r;
}
// `carry` is the shifter's, for the logical ones; the others take the flag. A subtraction is an addition of the complement, so that the carry means "no borrow".
template <int kArch, A32Memory kModel> inline uint32_t Core<kArch, kModel>::compute(Op op, uint32_t a, uint32_t b, uint32_t carry, bool sets) {
    A32Sum sum;
    switch (op) {
        case Op::And: case Op::Tst: return logical(a & b, carry, sets);
        case Op::Eor: case Op::Teq: return logical(a ^ b, carry, sets);
        case Op::Orr: return logical(a | b, carry, sets);
        case Op::Mov: return logical(b, carry, sets);
        case Op::Bic: return logical(a & ~b, carry, sets);
        case Op::Mvn: return logical(~b, carry, sets);
        case Op::Sub: case Op::Cmp: sum = a32_add(a, ~b, 1); break;
        case Op::Rsb: sum = a32_add(b, ~a, 1); break;
        case Op::Adc: sum = a32_add(a, b, c.c); break;
        case Op::Sbc: sum = a32_add(a, ~b, c.c); break;
        case Op::Rsc: sum = a32_add(b, ~a, c.c); break;
        default: sum = a32_add(a, b, 0); break;                 // add, cmn
    }
    if (sets) {
        c.n = sum.value >> 31;
        c.z = sum.value == 0;
        c.c = sum.carry;
        c.v = sum.overflow;
    }
    return sum.value;
}

template <int kArch, A32Memory kModel> inline Go Core<kArch, kModel>::data(uint32_t w) {
    const Op op = Op(w >> 21 & 15);
    const uint32_t n = w >> 16 & 15, d = w >> 12 & 15;
    const bool sets = w >> 20 & 1, compares = op >= Op::Tst && op <= Op::Cmn, alone = op == Op::Mov || op == Op::Mvn;         // alone: there is no first operand
    if (kStrict && ((compares && d) || (alone && n))) return undefined(w);
    uint32_t carry = c.c, ahead = 8, b;
    if (w >> 25 & 1) {
        const uint32_t turn = w >> 7 & 30;
        b = a32_ror(w & 0xFF, turn);
        if (turn) carry = b >> 31;
    } else if (w >> 4 & 1) {                                    // the amount is read first, and then pc has gone on
        const uint32_t s = w >> 8 & 15;
        if (kStrict && s == 15) return undefined(w);
        ahead = 12;
        b = shift_by(w >> 5 & 3, reg(w & 15, 12), reg(s, 8) & 0xFF, carry);
        time_internal(1);
    } else b = shifted(w, carry);
    const uint32_t a = reg(n, ahead);

    if (d != 15) [[likely]] {
        const uint32_t r = compute(op, a, b, carry, sets);
        if (!compares) c.r[d] = r;
        return Go::On;
    }
    const bool saved = a32_has_saved_status(c);
    if (compares) {                                             // the 26-bit cmpp of old: on the ARM7TDMI the saved status register comes back, and nothing goes to pc
        compute(op, a, b, carry, true);
        if (saved) a32_set_status(c, a32_saved_status(c), 15);
        return Go::On;
    }
    if (sets) {                                                 // movs pc, lr. In user and system mode, which have no saved status, the ARM7TDMI sets the flags as for any register
        const uint32_t to = compute(op, a, b, carry, kArch == 4 && !saved);
        time_branch();
        a32_exception_return(c, base, to);
        return Go::Left;
    }
    return goes(compute(op, a, b, carry, false) & ~3u, n == 15 && !alone);
}

}  // namespace nue::legacy::arm::interp
