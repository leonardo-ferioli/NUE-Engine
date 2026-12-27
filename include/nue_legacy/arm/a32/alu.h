// Arithmetic of the 32-bit ARM processors where C++ says something else or nothing: shifts by 32 and more, carries, saturation. Every function is pure except for the
// carry (`cy`, 0 or 1) or the sticky flag it is given.
#pragma once
#include <cstdint>

namespace nue::legacy::arm {

// ---- the shifter. By a register the amount is its low byte, 0 to 255; by an immediate the tool gives 1 to 32
constexpr uint32_t a32_lsl(uint32_t v, uint32_t n) { return n < 32 ? v << n : 0; }
constexpr uint32_t a32_lsr(uint32_t v, uint32_t n) { return n < 32 ? v >> n : 0; }
constexpr uint32_t a32_asr(uint32_t v, uint32_t n) { return uint32_t(int32_t(v) >> (n < 32 ? n : 31)); }
constexpr uint32_t a32_ror(uint32_t v, uint32_t n) { n &= 31; return n ? v >> n | v << (32 - n) : v; }
constexpr uint32_t a32_rrx(uint32_t v, uint32_t c) { return c << 31 | v >> 1; }

// The same with the carry out. An amount of 0 leaves the carry as it was.
constexpr uint32_t a32_lsl_c(uint32_t v, uint32_t n, uint32_t& cy) {
    if (n == 0) return v;
    cy = n <= 32 ? v >> (32 - n) & 1 : 0;
    return a32_lsl(v, n);
}
constexpr uint32_t a32_lsr_c(uint32_t v, uint32_t n, uint32_t& cy) {
    if (n == 0) return v;
    cy = n <= 32 ? v >> (n - 1) & 1 : 0;
    return a32_lsr(v, n);
}
constexpr uint32_t a32_asr_c(uint32_t v, uint32_t n, uint32_t& cy) {
    if (n == 0) return v;
    cy = n < 32 ? v >> (n - 1) & 1 : v >> 31;
    return a32_asr(v, n);
}
constexpr uint32_t a32_ror_c(uint32_t v, uint32_t n, uint32_t& cy) {
    if (n == 0) return v;
    v = a32_ror(v, n);
    cy = v >> 31;
    return v;
}
constexpr uint32_t a32_rrx_c(uint32_t v, uint32_t& cy) {
    const uint32_t r = a32_rrx(v, cy);
    cy = v & 1;
    return r;
}

// ---- addition. Subtraction is a + ~b + 1, so that the carry means "no borrow", as the processor has it
struct A32Sum { uint32_t value, carry, overflow; };
constexpr A32Sum a32_add(uint32_t a, uint32_t b, uint32_t carry) {
    const uint64_t wide = uint64_t(a) + b + carry;
    const uint32_t r = uint32_t(wide);
    return {r, uint32_t(wide >> 32), (~(a ^ b) & (a ^ r)) >> 31};
}
constexpr A32Sum a32_sub(uint32_t a, uint32_t b) { return a32_add(a, ~b, 1); }

// ---- saturation (v5te): the sticky flag is set, never cleared
constexpr uint32_t a32_saturate(int64_t v, uint32_t& q) {
    if (v > INT32_MAX) { q = 1; return uint32_t(INT32_MAX); }
    if (v < INT32_MIN) { q = 1; return uint32_t(INT32_MIN); }
    return uint32_t(int32_t(v));
}
constexpr uint32_t a32_qadd(uint32_t m, uint32_t n, uint32_t& q) { return a32_saturate(int64_t(int32_t(m)) + int32_t(n), q); }
constexpr uint32_t a32_qsub(uint32_t m, uint32_t n, uint32_t& q) { return a32_saturate(int64_t(int32_t(m)) - int32_t(n), q); }
constexpr uint32_t a32_qdadd(uint32_t m, uint32_t n, uint32_t& q) { return a32_qadd(m, a32_saturate(2 * int64_t(int32_t(n)), q), q); }
constexpr uint32_t a32_qdsub(uint32_t m, uint32_t n, uint32_t& q) { return a32_qsub(m, a32_saturate(2 * int64_t(int32_t(n)), q), q); }

// ---- multiplication of halves (v5te). The products of two halves and the upper 32 of 48 bits always fit; only the addition behind them can overflow, and then the
// result is what is left of it and the sticky flag remembers
constexpr int32_t a32_low(uint32_t v) { return int16_t(uint16_t(v)); }
constexpr int32_t a32_high(uint32_t v) { return int32_t(v) >> 16; }
constexpr int32_t a32_mulw(uint32_t m, int32_t half) { return int32_t((int64_t(int32_t(m)) * half) >> 16); }
constexpr uint32_t a32_accumulate(int32_t product, uint32_t n, uint32_t& q) {
    const int64_t sum = int64_t(product) + int32_t(n);
    if (sum != int32_t(sum)) q = 1;
    return uint32_t(sum);
}

constexpr uint32_t a32_clz(uint32_t v) { return v ? uint32_t(__builtin_clz(v)) : 32; }

}  // namespace nue::legacy::arm
