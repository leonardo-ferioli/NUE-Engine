// Between integers and numbers with a fraction, and decisions about the latter: the rounding of x87 changes for each cast and comes back, unsigned integers have no
// instruction of their own, and comparisons go through the status word or into the flags.
#include "programs.h"

static const double values[] = {0, 0.5, 0.999999, 1, 1.5, 2.5, -0.5, -1.5, -2.5, 1000000.75, -1000000.75, 2147483646.5, -2147483647.5, 4294967294.5, 1e15, -1e15, 0x1.fffffffffffffp+52, 1e-300};

static APART i32 to_int(double v) { return (i32)v; }
static APART u32 to_unsigned(double v) { return (u32)v; }
static APART i64 to_long(double v) { return (i64)v; }
static APART double from_int(i32 v) { return v; }
static APART double from_unsigned(u32 v) { return v; }
static APART double from_long(i64 v) { return (double)v; }
static APART float narrow(double v) { return (float)v; }
static APART double widen(float v) { return v; }
static APART int relation(double a, double b) { return (a < b) | (a <= b) << 1 | (a == b) << 2 | (a != b) << 3 | (a > b) << 4 | (a >= b) << 5 | !(a < b) << 6 | !(a >= b) << 7; }
static APART double smaller(double a, double b) { return a < b ? a : b; }
static APART double series(int n) { double v = 0, term = 1; for (int k = 1; k < n; ++k) { v += term; term /= k; } return v; }
static APART double floor_of(double v) { const i64 i = (i64)v; return (double)(i - ((double)i > v)); }

void conversions(void) {
    for (i32 n = 0; n < COUNT(values); ++n) {
        const double v = values[n];
        if (v > -2147483648.0 && v < 2147483647.0) put_line("int", (u32)to_int(v));
        if (v >= 0 && v < 4294967295.0) put_line("unsigned", to_unsigned(v));
        put_long((u64)to_long(v)); put_char(' ');
        put_float(narrow(v)); put_char(' ');
        put_double(widen(narrow(v))); put_char(' ');
        put_double(floor_of(v)); put_char(' ');
        put_double(-__builtin_fabs(v)); put_char('\n');
        for (i32 k = 0; k < COUNT(values); ++k) { put_hex((u32)relation(v, values[k])); put_char(' '); }
        put_double(smaller(v, values[(n + 5) % COUNT(values)])); put_char('\n');
    }
    const double none = values[0] / values[0];                              // the one comparison that is false both ways
    put_hex((u32)relation(none, 1)); put_hex((u32)relation(1, none)); put_hex((u32)relation(none, none)); put_char('\n');
    static const u32 integers[] = {0, 1, 0x7FFFFFFF, 0x80000000, 0xFFFFFFFF, 0x01000001, 0xFFFFFF7F};
    for (i32 n = 0; n < COUNT(integers); ++n) {
        put_double(from_int((i32)integers[n])); put_char(' ');
        put_double(from_unsigned(integers[n])); put_char(' ');
        put_double(from_long((i64)((u64)integers[n] << 20))); put_char(' ');
        put_float((float)(i32)integers[n]); put_char('\n');
    }
    for (int n = 1; n < 25; n += 4) { put_double(series(n)); put_char('\n'); }
}
