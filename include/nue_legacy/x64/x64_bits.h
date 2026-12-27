// Shifts and rotates, double shifts, bit tests, bit scans and counts, BMI1, crc32. Written with src/legacy/x64/recomp/emit_bits.cpp; what is covered and where
// it differs from the processor: src/legacy/x64/recomp/notes/bits.md. Included by x64_context.h, after X64Context, x64_memory.h and x64_flags.h.
//
// `live` and T are as in x64_flags.h: the flags somebody reads, a constant, and the unsigned type of the operand's width. A flag that is undefined stays as it
// was, with one exception: OF of a shift or a rotate, which has a meaning for a count of 1 only, is computed in the same way for every other count. That is
// what AMD's processors do, and it saves a test of the count.
#ifndef NUE_LEGACY_X64_BITS_H
#define NUE_LEGACY_X64_BITS_H

#if defined(__ARM_FEATURE_CRC32)
#include <arm_acle.h>
#endif

// ---------------------------------------------------------------------------------------------------- shifts and rotates
// The count as the processor takes it: 5 bits, 6 for 64-bit operands. For 8 and 16 bits that can be more than the width. A count of 0 changes no flag.
template <class T> X64_INLINE unsigned x64_shift_count(uint8_t count) { return count & (sizeof(T) == 8 ? 63u : 31u); }

// The last bit that leaves `a` when it moves k bits, k from 1 on: 0 when it was empty before that.
template <class T> X64_INLINE uint8_t x64_out_left(T a, unsigned k) {
    if constexpr (sizeof(T) == 8) return uint8_t(a >> (64 - k) & 1);
    else return uint8_t(uint64_t(a) << k >> (sizeof(T) * 8) & 1);
}
template <class T> X64_INLINE uint8_t x64_out_right(T a, unsigned k) { return uint8_t(uint64_t(a) >> (k - 1) & 1); }

// CF and OF. OF says that a move by one bit changed the sign: the old one is in the carry after a move to the left, one place below the top after a move to the
// right.
template <class T> X64_INLINE void x64_left_flags(X64Context& c, T r, uint8_t carry, uint32_t live) {
    if (live & X64_F_CF) c.cf = carry;
    if (live & X64_F_OF) c.of = uint8_t(x64_msb(r) ^ carry);
}
template <class T> X64_INLINE void x64_right_flags(X64Context& c, T r, uint8_t carry, uint32_t live) {
    if (live & X64_F_CF) c.cf = carry;
    if (live & X64_F_OF) c.of = x64_msb(T(r ^ T(r << 1)));
}

template <class T> X64_INLINE T x64_shl(X64Context& c, T a, uint8_t count, uint32_t live) {
    const unsigned k = x64_shift_count<T>(count);
    const T r = T(uint64_t(a) << k);
    if (k != 0) {
        x64_left_flags<T>(c, r, x64_out_left<T>(a, k), live);
        x64_result_flags(c, r, live);
    }
    return r;
}
template <class T> X64_INLINE T x64_shr(X64Context& c, T a, uint8_t count, uint32_t live) {
    const unsigned k = x64_shift_count<T>(count);
    const T r = T(uint64_t(a) >> k);
    if (k != 0) {
        x64_right_flags<T>(c, r, x64_out_right<T>(a, k), live);
        x64_result_flags(c, r, live);
    }
    return r;
}
template <class T> X64_INLINE T x64_sar(X64Context& c, T a, uint8_t count, uint32_t live) {
    const unsigned k = x64_shift_count<T>(count);
    const int64_t s = typename X64Wide<T>::Signed(a);
    const T r = T(s >> k);
    if (k != 0) {
        x64_right_flags<T>(c, r, uint8_t(s >> (k - 1) & 1), live);
        x64_result_flags(c, r, live);
    }
    return r;
}

// Rotates leave SF, ZF, PF and AF alone. A count that is a multiple of the width and not 0 moves nothing and still sets CF.
template <class T> X64_INLINE T x64_rol(X64Context& c, T a, uint8_t count, uint32_t live) {
    constexpr unsigned n = sizeof(T) * 8;
    const unsigned k = x64_shift_count<T>(count);
    const T r = T(a << (k & (n - 1)) | a >> ((0u - k) & (n - 1)));
    if (k != 0) x64_left_flags<T>(c, r, uint8_t(r & 1), live);
    return r;
}
template <class T> X64_INLINE T x64_ror(X64Context& c, T a, uint8_t count, uint32_t live) {
    constexpr unsigned n = sizeof(T) * 8;
    const unsigned k = x64_shift_count<T>(count);
    const T r = T(a >> (k & (n - 1)) | a << ((0u - k) & (n - 1)));
    if (k != 0) x64_right_flags<T>(c, r, x64_msb(r), live);
    return r;
}

// Through the carry: a rotate of width + 1 bits, CF above the operand. For 8 and 16 bits the count goes round that circle; a whole turn changes nothing.
template <class T> X64_INLINE unsigned x64_carry_count(uint8_t count) {
    constexpr unsigned n = sizeof(T) * 8;
    return n < 32 ? x64_shift_count<T>(count) % (n + 1) : x64_shift_count<T>(count);
}
template <class T> X64_INLINE T x64_rcl(X64Context& c, T a, uint8_t count, uint32_t live) {
    constexpr unsigned n = sizeof(T) * 8;
    const unsigned k = x64_carry_count<T>(count);
    if (k == 0) return a;
    const T r = T(uint64_t(a) << k | uint64_t(c.cf) << (k - 1) | uint64_t(a) >> (n - k) >> 1);
    x64_left_flags<T>(c, r, uint8_t(uint64_t(a) >> (n - k) & 1), live);
    return r;
}
template <class T> X64_INLINE T x64_rcr(X64Context& c, T a, uint8_t count, uint32_t live) {
    constexpr unsigned n = sizeof(T) * 8;
    const unsigned k = x64_carry_count<T>(count);
    if (k == 0) return a;
    const T r = T(uint64_t(a) >> k | uint64_t(c.cf) << (n - k) | uint64_t(a) << (n - k) << 1);
    x64_right_flags<T>(c, r, x64_out_right<T>(a, k), live);
    return r;
}

// a moves and the bits of b follow it. 16-bit operands and a count above 16 are undefined: an AMD processor lets b follow once more, and CF is 0.
template <class T> X64_INLINE T x64_shld(X64Context& c, T a, T b, uint8_t count, uint32_t live) {
    constexpr unsigned n = sizeof(T) * 8;
    const unsigned k = x64_shift_count<T>(count);
    if (k == 0) return a;
    T r;
    if constexpr (n == 16) r = T((uint64_t(a) << 32 | uint64_t(b) << 16 | uint64_t(b)) << k >> 32);
    else r = T(a << k | b >> (n - k));
    x64_left_flags<T>(c, r, x64_out_left<T>(a, k), live);
    x64_result_flags(c, r, live);
    return r;
}
template <class T> X64_INLINE T x64_shrd(X64Context& c, T a, T b, uint8_t count, uint32_t live) {
    constexpr unsigned n = sizeof(T) * 8;
    const unsigned k = x64_shift_count<T>(count);
    if (k == 0) return a;
    T r;
    if constexpr (n == 16) r = T((uint64_t(b) << 32 | uint64_t(b) << 16 | uint64_t(a)) >> k);
    else r = T(a >> k | b << (n - k));
    x64_right_flags<T>(c, r, x64_out_right<T>(a, k), live);
    x64_result_flags(c, r, live);
    return r;
}

// ---------------------------------------------------------------------------------------------------- bit tests
// CF is the bit; the other flags stay. The offset is taken modulo the width: with a memory operand and an offset in a register, x64_bit_address has already
// moved.
template <class T> X64_INLINE T x64_bit(T offset) { return T(T(1) << (offset & (sizeof(T) * 8 - 1))); }
template <class T> X64_INLINE void x64_bt(X64Context& c, T a, T offset, uint32_t live) {
    if (live & X64_F_CF) c.cf = uint8_t(a >> (offset & (sizeof(T) * 8 - 1)) & 1);
}
template <class T> X64_INLINE T x64_bts(X64Context& c, T a, T offset, uint32_t live) { x64_bt<T>(c, a, offset, live); return T(a | x64_bit<T>(offset)); }
template <class T> X64_INLINE T x64_btr(X64Context& c, T a, T offset, uint32_t live) { x64_bt<T>(c, a, offset, live); return T(a & T(~x64_bit<T>(offset))); }
template <class T> X64_INLINE T x64_btc(X64Context& c, T a, T offset, uint32_t live) { x64_bt<T>(c, a, offset, live); return T(a ^ x64_bit<T>(offset)); }

// Memory and an offset in a register: a string of bits that starts at `address` and goes on in both directions, for the offset has a sign. Where the operand is
// that holds the bit; it is a whole number of operands away.
template <class T> X64_INLINE uint64_t x64_bit_address(uint64_t address, T offset) {
    constexpr unsigned shift = sizeof(T) == 2 ? 4 : sizeof(T) == 4 ? 5 : 6;
    return address + uint64_t(int64_t(typename X64Wide<T>::Signed(offset)) >> shift) * sizeof(T);
}

// ---------------------------------------------------------------------------------------------------- scans and counts
// bsf and bsr. False: no bit is set, and the destination keeps all its 64 bits, also with 32-bit operands.
template <class T> X64_INLINE bool x64_bsf(X64Context& c, T a, T& index, uint32_t live) {
    if (live & X64_F_ZF) c.zf = a == 0;
    if (a == 0) return false;
    index = T(__builtin_ctzll(a));
    return true;
}
template <class T> X64_INLINE bool x64_bsr(X64Context& c, T a, T& index, uint32_t live) {
    if (live & X64_F_ZF) c.zf = a == 0;
    if (a == 0) return false;
    index = T(63 - __builtin_clzll(a));
    return true;
}

template <class T> X64_INLINE T x64_popcnt(X64Context& c, T a, uint32_t live) {
    if (live & X64_F_CF) c.cf = 0;
    if (live & X64_F_PF) c.pf = 0;
    if (live & X64_F_AF) c.af = 0;
    if (live & X64_F_ZF) c.zf = a == 0;
    if (live & X64_F_SF) c.sf = 0;
    if (live & X64_F_OF) c.of = 0;
    return T(__builtin_popcountll(a));
}
template <class T> X64_INLINE T x64_lzcnt(X64Context& c, T a, uint32_t live) {
    constexpr int n = sizeof(T) * 8;
    const T r = T(a == 0 ? n : __builtin_clzll(a) - (64 - n));
    if (live & X64_F_CF) c.cf = a == 0;
    if (live & X64_F_ZF) c.zf = r == 0;
    return r;
}
template <class T> X64_INLINE T x64_tzcnt(X64Context& c, T a, uint32_t live) {
    constexpr int n = sizeof(T) * 8;
    const T r = T(a == 0 ? n : __builtin_ctzll(a));
    if (live & X64_F_CF) c.cf = a == 0;
    if (live & X64_F_ZF) c.zf = r == 0;
    return r;
}

// ---------------------------------------------------------------------------------------------------- BMI1
template <class T> X64_INLINE T x64_andn(X64Context& c, T a, T b, uint32_t live) { return x64_logic<T>(c, T(~a & b), live & ~uint32_t(X64_F_PF)); }

// `control`: the first bit in its low byte, how many in the next one. Bits past the operand are zeros.
template <class T> X64_INLINE T x64_bextr(X64Context& c, T a, T control, uint32_t live) {
    constexpr unsigned n = sizeof(T) * 8;
    const unsigned start = unsigned(control & 0xFF), length = unsigned(control >> 8 & 0xFF);
    const T from = start < n ? T(a >> start) : T(0);
    const T r = length < n ? T(from & T((T(1) << length) - 1)) : from;
    return x64_logic<T>(c, r, live & ~uint32_t(X64_F_SF | X64_F_PF));
}

template <class T> X64_INLINE T x64_lowest_flags(X64Context& c, T r, bool carry, uint32_t live) {
    if (live & X64_F_CF) c.cf = carry;
    return x64_logic<T>(c, r, live & ~uint32_t(X64_F_CF | X64_F_PF));
}
// The lowest bit that is set alone; everything up to it, which is never 0; everything but it.
template <class T> X64_INLINE T x64_blsi(X64Context& c, T a, uint32_t live) { return x64_lowest_flags<T>(c, T(a & T(0 - a)), a != 0, live); }
template <class T> X64_INLINE T x64_blsmsk(X64Context& c, T a, uint32_t live) { return x64_lowest_flags<T>(c, T(a ^ T(a - 1)), a == 0, live); }
template <class T> X64_INLINE T x64_blsr(X64Context& c, T a, uint32_t live) { return x64_lowest_flags<T>(c, T(a & T(a - 1)), a == 0, live); }

// ---------------------------------------------------------------------------------------------------- crc32
// CRC-32C (Castagnoli), lowest bit first, without the inversions at the start and the end: those are the program's. No flags.
struct X64Crc32c {
    uint32_t entry[256];
    constexpr X64Crc32c() : entry{} {
        for (uint32_t i = 0; i < 256; ++i) {
            uint32_t v = i;
            for (int bit = 0; bit < 8; ++bit) v = (v >> 1) ^ ((v & 1) != 0 ? 0x82F63B78u : 0u);
            entry[i] = v;
        }
    }
};
inline constexpr X64Crc32c x64_crc32c{};
template <class T> X64_INLINE uint32_t x64_crc32_table(uint32_t crc, T data) {
    for (unsigned i = 0; i < sizeof(T); ++i) crc = (crc >> 8) ^ x64_crc32c.entry[uint8_t(crc ^ uint32_t(uint64_t(data) >> (8 * i)))];
    return crc;
}
template <class T> X64_INLINE uint32_t x64_crc32(uint32_t crc, T data) {
#if defined(__SSE4_2__)
    if constexpr (sizeof(T) == 1) return __builtin_ia32_crc32qi(crc, data);
    else if constexpr (sizeof(T) == 2) return __builtin_ia32_crc32hi(crc, data);
    else if constexpr (sizeof(T) == 4) return __builtin_ia32_crc32si(crc, data);
    else return uint32_t(__builtin_ia32_crc32di(crc, data));
#elif defined(__ARM_FEATURE_CRC32)
    if constexpr (sizeof(T) == 1) return __crc32cb(crc, data);
    else if constexpr (sizeof(T) == 2) return __crc32ch(crc, data);
    else if constexpr (sizeof(T) == 4) return __crc32cw(crc, data);
    else return __crc32cd(crc, data);
#else
    return x64_crc32_table<T>(crc, data);
#endif
}

#endif  // NUE_LEGACY_X64_BITS_H
