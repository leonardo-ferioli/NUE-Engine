// 64-bit integers in pairs of registers: carries, borrows, comparisons that need both halves, shifts by a variable, and divisions that a C library has functions for.
#include "programs.h"

static APART u64 any(Random* r) {
    const u64 v = (u64)next_random(r) << 32 | next_random(r);
    switch (next_random(r) & 7) { case 0: return v >> 40; case 1: return (u32)v; case 2: return ~(v >> 33); case 3: return v & 0xFFFFFFFF00000000ull; default: return v; }
}
static APART u64 power(u64 base, u32 exponent) { u64 v = 1; for (; exponent; exponent >>= 1, base *= base) if (exponent & 1) v *= base; return v; }
static APART u64 divisor(u64 a, u64 b) { while (b) { const u64 t = a % b; a = b; b = t; } return a; }
static APART u32 root(u64 v) {
    u64 low = 0, high = 0xFFFFFFFF;
    while (low < high) { const u64 middle = (low + high + 1) >> 1; if (middle * middle <= v) low = middle; else high = middle - 1; }
    return (u32)low;
}
static APART i64 fixed_multiply(i64 a, i64 b) { return (i64)((u64)(a >> 16) * (u64)(b >> 16) + ((u64)(a & 0xFFFF) * (u64)(b & 0xFFFFFFFF) >> 32)); }
static APART i32 ones(u64 v) { i32 n = 0; for (; v; v &= v - 1) ++n; return n; }
static APART u64 reversed(u64 v) { u64 r = 0; for (int n = 0; n < 64; ++n) { r = r << 1 | (v & 1); v >>= 1; } return r; }

void wide_numbers(void) {
    Random r = {4242};
    u64 h = 0;
    for (int n = 0; n < 200; ++n) {
        const u64 a = any(&r), b = any(&r) | 1;
        const i64 s = (i64)a, t = (i64)b;
        const u32 by = next_random(&r) & 63;
        const u64 results[] = {a + b, a - b, a * b, a / b, a % b, (u64)(s / (t == -1 ? 7 : t)), (u64)(s % (t == -1 ? 7 : t)), a << by, a >> by, (u64)(s >> by), a ^ ~b, 0 - a, (u64)fixed_multiply(s, t), reversed(a)};
        const u32 compared = (a < b) | (a <= b) << 1 | (s < t) << 2 | (s <= t) << 3 | (a == b) << 4 | (s < 0) << 5 | (a > 0xFFFFFFFFull) << 6;
        for (i32 k = 0; k < COUNT(results); ++k) h = (h ^ results[k]) * 0x100000001B3ull + k;
        h += compared;
        if (n < 12) for (i32 k = 0; k < COUNT(results); ++k) { put_long(results[k]); put_char(k + 1 < COUNT(results) ? ' ' : '\n'); }
        h += (u32)ones(a) + root(a);
    }
    put_long(h);
    put_char('\n');
    put_long(power(3, 40));
    put_char('\n');
    put_long(divisor(power(2, 40) * 81, power(6, 12)));
    put_char('\n');
    put_line("root", root(0xFFFFFFFFFFFFFFFFull));
}
