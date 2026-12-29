// Whole numbers of 8 to 64 bits: every operator, on the numbers where things go wrong and on others.
#include "subject.hpp"

namespace {

constexpr uint64_t kEdges[] = {0, 1, 2, 3, 7, 10, 0x7F, 0x80, 0xFF, 0x100, 0x7FFF, 0x8000, 0xFFFF, 0x12345678, 0x7FFFFFFF, 0x80000000, 0x80000001, 0xFFFFFFFF, 0x100000000, 0x123456789ABCDEF0,
                               0x7FFFFFFFFFFFFFFF, 0x8000000000000000, 0x8000000000000001, 0xFFFFFFFF00000000, 0xFFFFFFFFFFFFFFFE, 0xFFFFFFFFFFFFFFFF};

template <class T> NOINLINE uint64_t add_and_sub(T a, T b) { return uint64_t(T(a + b)) * 3 + uint64_t(T(a - b)) * 5 + uint64_t(T(-b)) + uint64_t(T(a + b * 4 - 9)); }
template <class T> NOINLINE uint64_t logic(T a, T b) { return uint64_t(T(a & b)) + uint64_t(T(a | b)) * 3 + uint64_t(T(a ^ b)) * 5 + uint64_t(T(a & ~b)) * 7 + uint64_t(T(a | ~b)) * 11 + uint64_t(T(a ^ ~b)) * 13; }
template <class T> NOINLINE uint64_t shifts(T a, uint32_t n) {                          // n is smaller than the number of bits
    using U = decltype(a + 0u);
    const uint32_t bits = sizeof(T) * 8;
    return uint64_t(T(U(a) << n)) + uint64_t(T(a >> n)) * 3 + uint64_t(T(U(a) << n | U(a) >> ((bits - n) & (bits - 1)))) * 7;
}
template <class T> NOINLINE uint64_t products(T a, T b, T c) {                          // of numbers without a sign, so that nothing overflows
    using U = decltype(a + 0u);                                                         // two of 16 bits would be multiplied as int
    return uint64_t(T(U(a) * b)) + uint64_t(T(U(a) * b + c)) * 3 + uint64_t(T(c - U(a) * b)) * 5;
}
template <class T> NOINLINE uint64_t quotients(T a, T b) { return uint64_t(T(a / b)) * 3 + uint64_t(T(a % b)); }
template <class T> NOINLINE uint64_t by_constants(T a) {
    return uint64_t(T(a / 3)) + uint64_t(T(a / 7)) * 3 + uint64_t(T(a % 10)) * 5 + uint64_t(T(a / 8)) * 7 + uint64_t(T(a % 16)) * 11 + uint64_t(T(a / 100)) * 13;
}
template <class T> NOINLINE uint32_t orders(T a, T b) {
    return uint32_t(a < b) | uint32_t(a <= b) << 1 | uint32_t(a > b) << 2 | uint32_t(a >= b) << 3 | uint32_t(a == b) << 4 | uint32_t(a != b) << 5 | uint32_t((a & b) != 0) << 6 |
           uint32_t(a < b && a != 0) << 7 | uint32_t(a > b || b == 7) << 8;
}
template <class T> NOINLINE uint64_t chosen(T a, T b, T c) {
    const T least = a < b ? a : b, most = a > c ? a : c;
    const uint64_t w = uint64_t(b);                                                     // without a sign, so that nothing overflows
    return uint64_t(least) + uint64_t(most) * 3 + uint64_t(a == b ? c : T(~c)) * 5 + uint64_t(a < c ? T(w + 1) : T(0 - w)) * 7;
}
template <class T> NOINLINE uint32_t overflows(T a, T b) {
    T r, s, p;
    const bool x = __builtin_add_overflow(a, b, &r), y = __builtin_sub_overflow(a, b, &s), z = __builtin_mul_overflow(a, b, &p);
    Sum sum;
    sum.add(uint64_t(r));
    sum.add(uint64_t(s));
    sum.add(uint64_t(p));
    return uint32_t(sum.value) << 3 | uint32_t(x) | uint32_t(y) << 1 | uint32_t(z) << 2;
}
NOINLINE uint64_t bits_of(uint64_t v) {
    const uint32_t w = uint32_t(v);
    uint64_t r = __builtin_bswap64(v) + __builtin_bswap32(w) * 3ull + __builtin_bswap16(uint16_t(v)) * 5ull + uint64_t(__builtin_popcountll(v)) * 7 + uint64_t(__builtin_popcount(w)) * 11;
    if (v) r += uint64_t(__builtin_clzll(v)) * 13 + uint64_t(__builtin_ctzll(v)) * 17;
    if (w) r += uint64_t(__builtin_clz(w)) * 19 + uint64_t(__builtin_ctz(w)) * 23;
    return r + uint64_t(__builtin_clrsbll(int64_t(v))) * 29 + uint64_t(__builtin_clrsb(int32_t(w))) * 31 + __builtin_bitreverse64(v) * 37 + __builtin_bitreverse32(w) * 41ull;
}
NOINLINE uint64_t widened(uint64_t v) {
    return uint64_t(int64_t(int8_t(v))) + uint64_t(int64_t(int16_t(v))) * 3 + uint64_t(int64_t(int32_t(v))) * 5 + uint8_t(v) * 7ull + uint16_t(v) * 11ull + uint32_t(v) * 13ull +
           uint64_t(uint32_t(int32_t(int8_t(v)))) * 17 + uint64_t(uint32_t(int32_t(int16_t(v)))) * 19;
}
struct Fields { uint32_t a : 3, b : 11, c : 1, d : 17; int32_t e : 5, f : 27; uint64_t g : 40, h : 24; };
NOINLINE uint64_t fields(uint64_t v, uint64_t w) {
    Fields x = {};
    x.a = v & 7;
    x.b = v >> 5 & 0x7FF;
    x.c = v >> 63;
    x.d = w & 0x1FFFF;
    x.e = int32_t(v & 15);
    x.f = int32_t(w >> 40 & 0x3FFFFFF);
    x.g = (v ^ w) & 0xFFFFFFFFFF;
    x.h = v >> 40;
    x.b += x.a;
    x.g -= x.h;
    return uint64_t(x.a) + x.b * 3ull + x.c * 5ull + x.d * 7ull + uint64_t(int64_t(x.e)) * 11 + uint64_t(int64_t(x.f)) * 13 + uint64_t(x.g) * 17 + uint64_t(x.h) * 19;
}

template <class T> void all_of(const char* name) {
    using U = decltype(T() + 0ull);                                                     // for what must not overflow
    Sum sums, bits, moved, times, parts, rest, picked, over;
    uint32_t less = 0;
    for (const uint64_t x : kEdges) for (const uint64_t y : kEdges) {
        const T a = T(x), b = T(y), c = T(x * 31 + y);
        const bool negative = T(-1) < T(0);
        if constexpr (T(-1) > T(0)) {
            sums.add(add_and_sub<T>(a, b));
            times.add(products<T>(a, b, c));
        }
        sums.add(uint64_t(T(U(a) + U(b))) ^ uint64_t(T(U(a) - U(b))) << 1);
        bits.add(logic<T>(a, b));
        for (uint32_t n = 0; n < sizeof(T) * 8; n += 5) moved.add(shifts<T>(a, n));
        if (b != 0 && !(negative && b == T(-1))) parts.add(quotients<T>(a, b));
        rest.add(by_constants<T>(a));
        less = less * 31 + orders<T>(a, b);
        picked.add(chosen<T>(a, b, c));
        over.add(uint64_t(overflows<T>(a, b)));
    }
    say("%s: sums %lx, logic %lx, shifts %lx, products %lx\n", name, sums.value, bits.value, moved.value, times.value);
    say("%s: quotients %lx, by constants %lx, orders %x, chosen %lx, overflows %lx\n", name, parts.value, rest.value, less, picked.value, over.value);
}

}  // namespace

SUBJECT(integers) {
    all_of<uint8_t>("u8");
    all_of<int8_t>("s8");
    all_of<uint16_t>("u16");
    all_of<int16_t>("s16");
    all_of<uint32_t>("u32");
    all_of<int32_t>("s32");
    all_of<uint64_t>("u64");
    all_of<int64_t>("s64");
    Sum bits, wide, parts;
    for (const uint64_t x : kEdges) {
        bits.add(bits_of(x));
        wide.add(widened(x));
        for (const uint64_t y : kEdges) parts.add(fields(x, y));
    }
    say("bits %lx, widened %lx, fields %lx\n", bits.value, wide.value, parts.value);
    say("%d %u %ld %lu %x %lx %s %c\n", hidden(-5), hidden(5u), hidden(int64_t(-6000000000)), hidden(uint64_t(6000000000)), hidden(0xABCDu), hidden(uint64_t(0xABCDEF0123)), "text", 'c');
    // With an argument of each kind behind the eight that fit into registers.
    say("%d %d %d %d %d %d %d %d %ld %d %f %f\n", 1, 2, 3, 4, 5, 6, 7, 8, hidden(int64_t(9)), hidden(10), hidden(1.5), hidden(-2.25));
}
