// `long double` where it has 80 bits: on PlayStation 4, not on Windows. It is the one thing here that only the x87 unit does. A machine without it cannot be
// asked what is right, so the answers are written down: long_double_expected.inc, which long_double.py makes.
#include "guest.h"

#if __LDBL_MANT_DIG__ == 64
static void put_long(const char* name, long double v) {
    u64 mantissa = 0, top = 0;
    memcpy(&mantissa, &v, 8);
    memcpy(&top, (const u8*)&v + 8, 2);
    put(name, mantissa);
    put("  and its sign and exponent", top);
}
NOINLINE long double long_add(long double a, long double b) { return a + b; }
NOINLINE long double long_subtract(long double a, long double b) { return a - b; }
NOINLINE long double long_multiply(long double a, long double b) { return a * b; }
NOINLINE long double long_divide(long double a, long double b) { return a / b; }
NOINLINE u32 long_order(long double a, long double b) { return (a < b) | (a == b) << 1 | (a > b) << 2 | (a <= b) << 3 | (u32)__builtin_isunordered(a, b) << 4; }
NOINLINE long double long_mixed(int a, long double b, double c, long double d, float e) { return a * b + c * d - e; }

EXPORT void long_double_main(u64 seed) {
    static long double (*const operations[4])(long double, long double) = {long_add, long_subtract, long_multiply, long_divide};
    const long double n = (long double)(s64)seed;
    put_long("number", n);
    put_long("third", n / 3);
    put_long("root", __builtin_sqrtl(n));
    long double harmonic = 0, e = 1, term = 1;
    for (int i = 1; i <= 100; ++i) harmonic += 1.0L / i;
    for (int i = 1; i <= 25; ++i) { term /= i; e += term; }
    put_long("harmonic", harmonic);
    put_long("e", e);
    long double v = n, w = 1.0L / 7;
    for (int i = 0; i < 40; ++i) { v = operations[(i * 7 + 3) & 3](v, w); w = operations[i & 1](w, 0.3L); }
    put_long("operations", v);
    put_long("mixed", long_mixed(-3, e, 0.1, harmonic, 0.7f));
    put_long("negative", -__builtin_fabsl(harmonic));
    put("as double", ({ const double d = (double)(n / 7); u64 b; memcpy(&b, &d, 8); b; }));
    put("as float", ({ const float f = (float)(n / 7); u32 b; memcpy(&b, &f, 4); (u64)b; }));
    put("as s64", (u64)(s64)(-n / 7));
    put("as s32", (u64)(s64)(s32)(harmonic * -1000));
    put("as u64", (u64)(harmonic * 3e18L));                                                               // over 2^63
    put_long("from u64", (long double)(seed * 0x9E3779B97F4A7C15ull | 1ull << 63));
    put_long("from double", (long double)0.1 + (long double)0.1f);
    put("order", long_order(e, harmonic) | long_order(harmonic, e) << 8 | long_order(e, e) << 16 | long_order(e, (n - n) / (n - n)) << 24);
}
#endif
