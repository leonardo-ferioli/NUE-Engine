// Loads and stores: single ones, halves and pairs, swp, blocks. What an address does that is no multiple of the size is the business of memory.h. The new base is written before the
// loaded value, which wins when both are the same register; a store reads its register before the base moves. ldrt and its relatives are ordinary accesses: nothing here is protected.
#pragma once
#include "core.hpp"

namespace nue::legacy::arm::interp {

// Bits 27 and 26 are 01: words and bytes, at a constant or a shifted register from the base.
template <int kArch, A32Memory kModel> inline Go Core<kArch, kModel>::single(uint32_t w) {
    const uint32_t n = w >> 16 & 15, d = w >> 12 & 15;
    const bool pre = w >> 24 & 1, up = w >> 23 & 1, byte = w >> 22 & 1, load = w >> 20 & 1, moves = !pre || (w >> 21 & 1), user = !pre && (w >> 21 & 1);
    uint32_t offset = w & 0xFFF;
    if (w >> 25 & 1) {
        if (kStrict && (w & 15) == 15) return undefined(w);
        uint32_t carry = c.c;
        offset = shifted(w, carry);
    }
    if (n == 15 && moves) return undefined(w);
    if (kStrict && d == 15 && (byte || user)) return undefined(w);
    const uint32_t from = reg(n, 8), moved = up ? from + offset : from - offset, a = pre ? moved : from;
    if (load) {
        const uint32_t v = byte ? a32_ldrb<kModel>(c, base, a) : ldr(a);
        if (moves) c.r[n] = moved;
        time_load(a, !byte);
        if (d == 15) return goes(loaded_key(v), n == 15);
        c.r[d] = v;
        return Go::On;
    }
    const uint32_t v = reg(d, 12);                              // pc is stored 12 further
    if (byte) a32_strb<kModel>(c, base, a, v);
    else a32_str<kModel, kArch>(c, base, a, v);
    if (moves) c.r[n] = moved;
    time_store(a, !byte);
    return Go::On;
}

// Bits 27 to 25 are 000, 7 and 4 are 1, and 6 and 5 are not 00: halfwords, signed bytes and, from the ARMv5TE on, pairs.
template <int kArch, A32Memory kModel> Go Core<kArch, kModel>::extra(uint32_t w) {
    const uint32_t n = w >> 16 & 15, d = w >> 12 & 15, m = w & 15, kind = w >> 5 & 3;
    const bool pre = w >> 24 & 1, up = w >> 23 & 1, constant = w >> 22 & 1, load = w >> 20 & 1, moves = !pre || (w >> 21 & 1), pair = !load && kind >= 2;
    if (n == 15 && moves) return undefined(w);
    if (pair && !kStrict) return undefined(w);
    if (kStrict && ((!pre && (w >> 21 & 1)) || (!constant && (m == 15 || (w >> 8 & 15))) || d == 15 || (pair && ((d & 1) || d == 14)))) return undefined(w);
    const uint32_t from = reg(n, 8), offset = constant ? (w >> 4 & 0xF0) | m : reg(m, 8), moved = up ? from + offset : from - offset, a = pre ? moved : from;
    if (load) {
        const uint32_t v = kind == 1 ? a32_ldrh<kModel, kArch>(c, base, a) : kind == 2 ? a32_ldrsb<kModel>(c, base, a) : a32_ldrsh<kModel, kArch>(c, base, a);
        if (moves) c.r[n] = moved;
        time_load(a, false);
        if (d == 15) return goes(loaded_key(v), false);
        c.r[d] = v;
    } else if (!pair) {
        a32_strh<kModel, kArch>(c, base, a, reg(d, 12));
        if (moves) c.r[n] = moved;
        time_store(a, false);
    } else if (kind == 2) {                                     // ldrd
        const uint32_t low = ld32(a), high = ld32(a + 4);
        if (moves) c.r[n] = moved;
        c.r[d] = low;
        c.r[d + 1] = high;
        time_load(a, true);
        time_words(a, 1);
    } else {                                                    // strd
        st32(a, c.r[d]);
        st32(a + 4, c.r[d + 1]);
        if (moves) c.r[n] = moved;
        time_store(a, true);
        time_words(a, 1);
    }
    return Go::On;
}

// swp and swpb: bits 27 to 23 are 00010, 21 and 20 are 00.
template <int kArch, A32Memory kModel> Go Core<kArch, kModel>::swap(uint32_t w) {
    const uint32_t n = w >> 16 & 15, d = w >> 12 & 15, m = w & 15;
    const bool byte = w >> 22 & 1;
    if (n == 15 || (w >> 8 & 15) || (kStrict && (d == 15 || m == 15))) return undefined(w);
    const uint32_t a = c.r[n], v = reg(m, 12), old = byte ? a32_swpb<kModel>(c, base, a, v) : a32_swp<kModel, kArch>(c, base, a, v);
    if (costs_) spend(costs_->internal + 2 * (byte ? costs_->half_n : costs_->word_n)[a >> 24]);
    if (d == 15) return goes(old & ~3u, false);
    c.r[d] = old;
    return Go::On;
}

// ldm, stm, push, pop. The lowest register is always at the lowest address, and the low two bits of the address do not count. With the base in the list the processors differ:
//   stm   ARM7TDMI, ARM11: the base moves after the first store, so one that is not the first of the list is stored as it is afterwards. ARM946E-S: stored as it was
//   ldm   ARM7TDMI, ARM11, and Thumb everywhere: the loaded value stays. ARM946E-S in ARM state: the moved base stays, unless it is the last of several registers
// With ^ the registers of the list are those of user mode; where the base goes, the ARM7TDMI writes into the register of user mode as well.
// Without registers the ARM7TDMI moves pc, and the base as if all sixteen were there. The ARM946E-S moves the base alone (GBATEK; not recorded).
template <int kArch, A32Memory kModel> Go Core<kArch, kModel>::block(uint32_t w, bool load, uint32_t n, uint32_t list, bool pre, bool up, bool moves, bool user) {
    uint32_t words = uint32_t(std::popcount(list));
    if (!list) {
        if (kArch > 5 || n == 15) return undefined(w);
        if (kArch == 5) { if (moves) c.r[n] += up ? 64 : 0u - 64; return Go::On; }
        list = 0x8000;
        words = 16;
    }
    if (n == 15 && (kStrict || (moves && !(load && list >> 15)))) return undefined(w);                       // a pc that is loaded wins over one that moves
    const uint32_t bytes = words * 4, from = reg(n, 8), moved = up ? from + bytes : from - bytes, first = up ? (pre ? from + 4 : from) : pre ? moved : moved + 4;
    const bool of_user = user && !(load && list >> 15), user_base = of_user && kArch == 4;                  // with pc in the list of an ldm the ^ is an exception return
    const auto move = [&] { if (user_base) a32_set_user_register(c, n, moved); else c.r[n] = moved; };
    uint32_t a = first;
    if (!load) {
        bool begun = false;
        for (uint32_t left = list; left; left &= left - 1, a += 4) {
            const uint32_t r = uint32_t(std::countr_zero(left));
            st32(a, of_user && r != 15 ? a32_user_register(c, r) : reg(r, thumb_ ? 6 : 12));
            if (!begun && moves && kArch != 5) move();
            begun = true;
        }
        if (moves && kArch == 5) move();
        time_store(first, true);
        time_words(first, words - 1);
        return Go::On;
    }
    uint32_t loaded[16];
    for (uint32_t left = list; left; left &= left - 1, a += 4) loaded[std::countr_zero(left)] = ld32(a);
    const bool base_wins = kArch == 5 && !thumb_ && (list >> n & 1) && (list == 1u << n || list >> (n + 1));
    if (moves && !base_wins) move();
    for (uint32_t left = list & 0x7FFF; left; left &= left - 1) {
        const uint32_t r = uint32_t(std::countr_zero(left));
        if (of_user) a32_set_user_register(c, r, loaded[r]);
        else c.r[r] = loaded[r];
    }
    if (moves && base_wins) move();
    time_load(first, true);
    time_words(first, words - 1);
    if (!(list >> 15)) return Go::On;
    if (user) {
        time_branch();
        a32_exception_return(c, base, loaded[15]);
        return Go::Left;
    }
    return goes(loaded_key(loaded[15]), false);
}

}  // namespace nue::legacy::arm::interp
