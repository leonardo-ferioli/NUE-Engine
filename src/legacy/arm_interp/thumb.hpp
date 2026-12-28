// Thumb state: the nineteen formats of the ARMv4T by bits 15 to 11, blx and bkpt of the ARMv5T, and the few that the ARMv6 added. Every operation on two low registers sets the
// flags; pc reads 4 further.
#pragma once
#include "data.hpp"
#include "media.hpp"
#include "memory.hpp"
#include "system.hpp"

namespace nue::legacy::arm::interp {

// Bits 15 to 10 are 010000: sixteen operations of rd with rm.
template <int kArch, A32Memory kModel> inline Go Core<kArch, kModel>::thumb_alu(uint32_t h) {
    uint32_t& r = c.r[h & 7];
    const uint32_t m = c.r[h >> 3 & 7], kind = h >> 6 & 15;
    switch (kind) {
        case 0: r = compute(Op::And, r, m, c.c, true); break;
        case 1: r = compute(Op::Eor, r, m, c.c, true); break;
        case 2: case 3: case 4: case 7: {                       // lsl, lsr, asr, ror by a register
            uint32_t carry = c.c;
            const uint32_t v = shift_by(kind == 7 ? 3 : kind - 2, r, m & 0xFF, carry);                       // before the carry is read: arguments have no order
            r = logical(v, carry, true);
            time_internal(1);
            break;
        }
        case 5: r = compute(Op::Adc, r, m, 0, true); break;
        case 6: r = compute(Op::Sbc, r, m, 0, true); break;
        case 8: compute(Op::Tst, r, m, c.c, true); break;
        case 9: r = compute(Op::Rsb, m, 0, 0, true); break;     // neg
        case 10: compute(Op::Cmp, r, m, 0, true); break;
        case 11: compute(Op::Cmn, r, m, 0, true); break;
        case 12: r = compute(Op::Orr, r, m, c.c, true); break;
        case 13:                                                // mul: C stays as it was
            r *= m;
            c.n = r >> 31;
            c.z = r == 0;
            time_multiply(0);
            break;
        case 14: r = compute(Op::Bic, r, m, c.c, true); break;
        default: r = compute(Op::Mvn, 0, m, c.c, true); break;
    }
    return Go::On;
}

// Bits 15 to 10 are 010001: add, cmp and mov of any registers, without flags but for cmp; bx and blx.
template <int kArch, A32Memory kModel> inline Go Core<kArch, kModel>::thumb_high(uint32_t h) {
    const uint32_t d = (h & 7) | (h >> 4 & 8), m = h >> 3 & 15, v = reg(m, 4);
    switch (h >> 8 & 3) {
        case 0:
            if (d != 15) { c.r[d] += v; return Go::On; }
            if (kStrict && m == 15) return undefined(h);
            return goes((pc_ + 4 + v) | 1, true);
        case 1:
            if (kStrict && d == 15) return undefined(h);
            compute(Op::Cmp, reg(d, 4), v, 0, true);
            return Go::On;
        case 2:
            if (d == 15) return goes(v | 1, false);
            c.r[d] = v;
            return Go::On;
        default:
            if (kStrict && (h & 7)) return undefined(h);
            if (h >> 7 & 1) {                                   // blx
                if (!kStrict || m == 15) return undefined(h);
                to_ = a32_key(v);
                back_ = next();
                return Go::Call;
            }
            if (kStrict && m == 15 && (pc_ & 2)) return undefined(h);
            return goes(a32_key(v), m == 15);                   // bx pc: to the ARM code behind it
    }
}

// Bits 15 to 12 are 1011: the stack pointer, push and pop, and what came later.
template <int kArch, A32Memory kModel> Go Core<kArch, kModel>::thumb_more(uint32_t h) {
    if ((h & 0x0F00) == 0) {                                    // add sp, sub sp
        const uint32_t v = (h & 0x7F) * 4;
        c.r[13] = h & 0x80 ? c.r[13] - v : c.r[13] + v;
        return Go::On;
    }
    if ((h & 0x0600) == 0x0400) {                               // push with lr, pop with pc
        const bool load = h >> 11 & 1;
        return block(h, load, 13, (h & 0xFF) | (h >> 8 & 1) << (load ? 15 : 14), !load, load, true, false);
    }
    if constexpr (kArch >= 6) {
        const uint32_t v = c.r[h >> 3 & 7], kind = h >> 6 & 3;
        uint32_t& r = c.r[h & 7];
        switch (h >> 8 & 15) {
            case 2: r = kind == 0 ? a32_sxth(v) : kind == 1 ? a32_sxtb(v) : kind == 2 ? a32_uxth(v) : a32_uxtb(v); return Go::On;
            case 10:
                if (kind == 2) return undefined(h);
                r = kind == 0 ? a32_rev(v) : kind == 1 ? a32_rev16(v) : a32_revsh(v);
                return Go::On;
            case 6: {
                if (h == 0xB650) return Go::On;                 // setend le
                if (h == 0xB658) return big_endian(h);          // setend be
                if ((h & 0xFFE8) != 0xB660 || !(h & 7)) return undefined(h);
                const uint32_t masks = (h & 1 ? uint32_t(kFiqOff) : 0u) | (h & 2 ? uint32_t(kIrqOff) : 0u);
                return state_change(masks, h & 0x10 ? masks : 0);
            }
            default: break;
        }
    }
    return undefined(h);                                        // bkpt is one of them
}

template <int kArch, A32Memory kModel> inline Go Core<kArch, kModel>::thumb(uint32_t h) {
    const uint32_t d = h & 7, n = h >> 3 & 7, wide = h >> 8 & 7, five = h >> 6 & 31, eight = h & 0xFF;
    const auto load = [&](uint32_t rd, uint32_t a) { c.r[rd] = ldr(a); time_load(a, true); return Go::On; };
    const auto store = [&](uint32_t rd, uint32_t a) { a32_str<kModel, kArch>(c, base, a, c.r[rd]); time_store(a, true); return Go::On; };
    size_ = 2;
    switch (h >> 11) {
        case 0: case 1: case 2: {                               // lsl, lsr, asr by a constant, which is 32 when it says 0 for the last two
            uint32_t carry = c.c;
            const uint32_t v = shift_by(h >> 11, c.r[n], five || h >> 11 == 0 ? five : 32, carry);
            c.r[d] = logical(v, carry, true);
            return Go::On;
        }
        case 3: {                                               // add, sub: a register, or a constant of three bits
            const uint32_t v = h & 0x400 ? h >> 6 & 7 : c.r[h >> 6 & 7];
            c.r[d] = compute(h & 0x200 ? Op::Sub : Op::Add, c.r[n], v, 0, true);
            return Go::On;
        }
        case 4: c.r[wide] = logical(eight, c.c, true); return Go::On;
        case 5: compute(Op::Cmp, c.r[wide], eight, 0, true); return Go::On;
        case 6: c.r[wide] = compute(Op::Add, c.r[wide], eight, 0, true); return Go::On;
        case 7: c.r[wide] = compute(Op::Sub, c.r[wide], eight, 0, true); return Go::On;
        case 8: return h & 0x400 ? thumb_high(h) : thumb_alu(h);
        case 9: return load(wide, ((pc_ + 4) & ~3u) + eight * 4);
        case 10: case 11: {                                     // at a register from the base
            const uint32_t a = c.r[n] + c.r[h >> 6 & 7];
            switch (h >> 9 & 7) {
                case 0: return store(d, a);
                case 1: a32_strh<kModel, kArch>(c, base, a, c.r[d]); time_store(a, false); return Go::On;
                case 2: a32_strb<kModel>(c, base, a, c.r[d]); time_store(a, false); return Go::On;
                case 3: c.r[d] = a32_ldrsb<kModel>(c, base, a); break;
                case 4: return load(d, a);
                case 5: c.r[d] = a32_ldrh<kModel, kArch>(c, base, a); break;
                case 6: c.r[d] = a32_ldrb<kModel>(c, base, a); break;
                default: c.r[d] = a32_ldrsh<kModel, kArch>(c, base, a); break;
            }
            time_load(a, false);
            return Go::On;
        }
        case 12: return store(d, c.r[n] + five * 4);
        case 13: return load(d, c.r[n] + five * 4);
        case 14: { const uint32_t a = c.r[n] + five; a32_strb<kModel>(c, base, a, c.r[d]); time_store(a, false); return Go::On; }
        case 15: { const uint32_t a = c.r[n] + five; c.r[d] = a32_ldrb<kModel>(c, base, a); time_load(a, false); return Go::On; }
        case 16: { const uint32_t a = c.r[n] + five * 2; a32_strh<kModel, kArch>(c, base, a, c.r[d]); time_store(a, false); return Go::On; }
        case 17: { const uint32_t a = c.r[n] + five * 2; c.r[d] = a32_ldrh<kModel, kArch>(c, base, a); time_load(a, false); return Go::On; }
        case 18: return store(wide, c.r[13] + eight * 4);
        case 19: return load(wide, c.r[13] + eight * 4);
        case 20: c.r[wide] = ((pc_ + 4) & ~3u) + eight * 4; return Go::On;
        case 21: c.r[wide] = c.r[13] + eight * 4; return Go::On;
        case 22: case 23: return thumb_more(h);
        case 24: return block(h, false, wide, eight, false, true, true, false);
        case 25: return block(h, true, wide, eight, false, true, !(eight >> wide & 1), false);              // a base in the list is loaded and does not move
        case 26: case 27: {
            const uint32_t cond = h >> 8 & 15;
            if (cond == 15) { to_ = eight; return Go::Svc; }
            if (cond == 14) return undefined(h);
            if (!holds(cond)) return Go::On;
            to_ = (pc_ + 4 + uint32_t(int32_t(h << 24) >> 23)) | 1;
            return Go::Near;
        }
        case 28: to_ = (pc_ + 4 + uint32_t(int32_t(h << 21) >> 20)) | 1; return Go::Near;
        case 30: {                                              // the first half of bl. With its second one it is a call; alone it is a constant for lr
            const uint32_t high = pc_ + 4 + uint32_t(int32_t(h << 21) >> 9), second = a32_load<kModel, uint16_t>(c, base, pc_ + 2), low = (second & 0x7FF) << 1;
            const bool blx = kStrict && (second & 0xF801) == 0xE800;
            if (second >> 11 != 31 && !blx) { c.r[14] = high; return Go::On; }
            size_ = 4;
            spend(costs_ ? cost_ : 0);
            to_ = blx ? (high + low) & ~3u : (high + low) | 1;
            back_ = (pc_ + 4) | 1;
            return Go::Call;
        }
        case 29:                                                // the second half alone: bl, and blx from the ARMv5 on
            if (!kStrict || (h & 1)) return undefined(h);
            [[fallthrough]];
        default: {
            const uint32_t to = c.r[14] + ((h & 0x7FF) << 1);
            to_ = h >> 12 & 1 ? to | 1 : to & ~3u;
            back_ = next();
            return Go::Call;
        }
    }
}

}  // namespace nue::legacy::arm::interp
