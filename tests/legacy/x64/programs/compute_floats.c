// Floats and vectors. Every result is one that IEEE 754 gives bit for bit: sums, products, quotients, square roots, conversions; nothing is contracted
// (-ffp-contract=off) and nothing is so small that PlayStation 4's setting, which makes subnormal numbers zero, would show.
#include "compute.h"

#define N 256
static float a32[N], b32[N], c32[N];
static double a64[N], b64[N], c64[N];
static s32 a_int[N], b_int[N];
static u16 a_short[N], b_short[N];
static u8 a_byte[N], b_byte[N], c_byte[N];
static float small_float(void) { return (float)((s32)(next() & 0xFFFFF) - 0x80000) / 1024.0f; }
static double small_double(void) { return (double)((s64)(next() & 0xFFFFFFFFFFull) - 0x8000000000ll) / 1048576.0; }

// ---------------------------------------------------------------------------------------------------- one at a time
API double compute_root(double v) {                    // Newton's, next to the instruction
    double x = v > 1 ? v : 1;
    for (int i = 0; i < 60; ++i) x = (x + v / x) * 0.5;
    return x;
}
API double compute_sine(double x) {                    // a series; x is small
    double term = x, sum = x;
    for (int k = 1; k < 12; ++k) { term *= -x * x / ((2 * k) * (2 * k + 1)); sum += term; }
    return sum;
}
API u32 compute_mandelbrot(double cr, double ci) {
    double r = 0, i = 0;
    u32 n = 0;
    while (n < 200 && r * r + i * i < 4.0) { const double t = r * r - i * i + cr; i = 2 * r * i + ci; r = t; ++n; }
    return n;
}
API double compute_floor(double v) {
#if defined(__SSE4_1__) || !defined(GUEST)
    return __builtin_floor(v);
#else                                                  // without the instruction it is a function of the C library, which is not here
    const double t = (double)(s64)v;
    return t > v ? t - 1 : t;
#endif
}
API u32 compute_order(double x, double y) {
    return (x < y) | (x <= y) << 1 | (x == y) << 2 | (x != y) << 3 | (x > y) << 4 | (x >= y) << 5 | (u32)__builtin_isunordered(x, y) << 6 | (u32)!(x < y) << 7;
}
API u32 compute_order_of_floats(float x, float y) {
    if (x < y) return 1;
    if (x > y) return 2;
    return x == y ? 3 : 4;
}
API float compute_clamp(float v, float low, float high) { return v < low ? low : v > high ? high : v; }

static void conversions(void) {
    u64 h = 0;
    for (int i = 0; i < 300; ++i) {
        const u64 r = next();
        const double d = (double)(s64)r, e = (double)r, f = (double)(s32)r, g = (double)(u32)r;
        const float s = (float)(s64)r, t = (float)r, u = (float)(s32)r, v = (float)(u32)r;
        h = mix(h, bits_of(d)); h = mix(h, bits_of(e)); h = mix(h, bits_of(f)); h = mix(h, bits_of(g));
        h = mix(h, bits_of_float(s)); h = mix(h, bits_of_float(t)); h = mix(h, bits_of_float(u)); h = mix(h, bits_of_float(v));
        const double x = small_double(), y = x < 0 ? -x : x;
        const float z = small_float();
        h = mix(h, (u64)(s64)x); h = mix(h, (u64)(s64)(s32)x); h = mix(h, (u32)y); h = mix(h, (u64)(y * 4294967296.0)); h = mix(h, (u64)(s64)(s16)z);
        h = mix(h, (u64)(y * 35184372088832.0));       // at 2^63 and over, which is another path
        h = mix(h, bits_of_float((float)x)); h = mix(h, bits_of((double)z)); h = mix(h, bits_of(compute_floor(x) + 0.0));
        h = mix(h, compute_order(x, small_double())); h = mix(h, compute_order_of_floats(z, small_float()));
        h = mix(h, bits_of_float(compute_clamp(z, -100, 100)));
        h = mix(h, bits_of(__builtin_fabs(x)) ^ bits_of(-x) ^ bits_of(__builtin_copysign(y, x)));
    }
    put("conversions", h);
    volatile double zero = 0, one = 1;
    const double infinite = one / zero, none = infinite - infinite;
    put("infinite", bits_of(infinite)); put("minus infinite", bits_of(-one / zero));
    put("orders", compute_order(none, 1) | compute_order(1, none) << 8 | compute_order(infinite, none) << 16 | compute_order(-infinite, infinite) << 24);
    put("no order", compute_order_of_floats((float)none, 1) * 10 + compute_order_of_floats((float)infinite, 1));
    put("minus zero", bits_of(-zero) ^ bits_of(-zero * one) << 1);
}
static void scalars(void) {
    u64 h = 0;
    for (int i = 0; i < 200; ++i) {
        const double x = small_double(), y = small_double() + 3000000.0;
        const float s = small_float(), t = small_float() + 2000.0f;
        h = mix(h, bits_of(x + y)); h = mix(h, bits_of(x * y)); h = mix(h, bits_of(x / y)); h = mix(h, bits_of(__builtin_sqrt(y)));
        h = mix(h, bits_of_float(s + t)); h = mix(h, bits_of_float(s * t)); h = mix(h, bits_of_float(s / t)); h = mix(h, bits_of_float(__builtin_sqrtf(t)));
        h = mix(h, bits_of(compute_root(y))); h = mix(h, bits_of(compute_sine(x / 1048576.0)));
    }
    put("scalars", h);
    u32 picture = 0;
    for (int y = -16; y <= 16; ++y) for (int x = -32; x < 16; ++x) picture = picture * 31 + compute_mandelbrot(x / 16.0, y / 16.0);
    put("mandelbrot", picture);
}

// ---------------------------------------------------------------------------------------------------- arrays, which the compiler makes vectors of
API void compute_saxpy(float* restrict to, const float* restrict x, const float* restrict y, float k, int n) {
    for (int i = 0; i < n; ++i) to[i] = x[i] * k + y[i];
}
API void compute_mixed_width(double* restrict to, const float* restrict x, const s32* restrict y, int n) {
    for (int i = 0; i < n; ++i) to[i] = x[i] * (double)y[i];
}
API void compute_choose(float* restrict to, const float* x, const float* y, int n) {
    for (int i = 0; i < n; ++i) to[i] = x[i] < y[i] ? x[i] + 1.0f : __builtin_fabsf(y[i]);
}
API s64 compute_sum(const s32* p, int n) { s64 sum = 0; for (int i = 0; i < n; ++i) sum += p[i]; return sum; }
API s32 compute_largest(const s32* p, int n) { s32 v = p[0]; for (int i = 1; i < n; ++i) v = p[i] > v ? p[i] : v; return v; }
API u32 compute_difference(const u8* a, const u8* b, int n) {
    u32 sum = 0;
    for (int i = 0; i < n; ++i) sum += (u32)(a[i] > b[i] ? a[i] - b[i] : b[i] - a[i]);
    return sum;
}
API void compute_blend(u8* restrict to, const u8* restrict a, const u8* restrict b, u32 share, int n) {
    for (int i = 0; i < n; ++i) to[i] = (u8)((a[i] * share + b[i] * (256 - share) + 128) >> 8);
}
API void compute_saturate(u16* restrict to, const u16* restrict a, const u16* restrict b, int n) {
    for (int i = 0; i < n; ++i) { const u32 v = (u32)a[i] + b[i]; to[i] = (u16)(v > 0xFFFF ? 0xFFFF : v); }
}
API void compute_scramble(s32* restrict to, const s32* restrict from, int n) {
    for (int i = 0; i < n; ++i) to[i] = (s32)((((u32)from[i] * 2654435761u >> 7) ^ (u32)(from[i] >> 3)) + (u32)i);
}
API void compute_every_other(float* restrict to, const float* restrict from, int n) { for (int i = 0; i < n; ++i) to[i] = from[i * 2] - from[i * 2 + 1]; }
API void compute_matrix(double* restrict to, const double* restrict a, const double* restrict b) {                          // 16 by 16
    for (int i = 0; i < 16; ++i) for (int j = 0; j < 16; ++j) {
        double sum = 0;
        for (int k = 0; k < 16; ++k) sum += a[i * 16 + k] * b[k * 16 + j];
        to[i * 16 + j] = sum;
    }
}
static void arrays(void) {
    memset(c32, 0, sizeof c32); memset(c64, 0, sizeof c64); memset(b_int, 0, sizeof b_int); memset(c_byte, 0, sizeof c_byte);      // as in the first run
    for (int i = 0; i < N; ++i) {
        const u64 r = next();
        a32[i] = small_float(); b32[i] = small_float(); a64[i] = small_double(); b64[i] = small_double();
        a_int[i] = (s32)r; a_short[i] = (u16)(r >> 32); b_short[i] = (u16)(r >> 48); a_byte[i] = (u8)(r >> 8); b_byte[i] = (u8)(r >> 24);
    }
    u64 h = 0;
    for (int n = N - 20; n < N; ++n) {                 // lengths that are not a whole number of vectors
        compute_saxpy(c32, a32, b32, 1.75f, n); h = mix(h, compute_hash(c32, sizeof c32));
        compute_choose(c32, a32, b32, n); h = mix(h, compute_hash(c32, sizeof c32));
        compute_mixed_width(c64, a32, a_int, n);
        for (int i = 0; i < n; ++i) h = mix(h, bits_of(c64[i] + 0.0));
        h = mix(h, (u64)compute_sum(a_int, n)); h = mix(h, (u64)(s64)compute_largest(a_int, n)); h = mix(h, compute_difference(a_byte, b_byte, n));
        compute_blend(c_byte, a_byte, b_byte, (u32)n & 255, n); h = mix(h, compute_hash(c_byte, sizeof c_byte));
        compute_scramble(b_int, a_int, n); h = mix(h, compute_hash(b_int, sizeof b_int));
    }
    compute_saturate(a_short, a_short + N / 2, b_short, N / 2); h = mix(h, compute_hash(a_short, sizeof a_short));
    compute_every_other(c32, a32, N / 2); h = mix(h, compute_hash(c32, sizeof c32));
    put("arrays", h);
    compute_matrix(c64, a64, b64);
    put("matrix", compute_hash(c64, sizeof c64));
}

// ---------------------------------------------------------------------------------------------------- vectors in the source
typedef float f4 __attribute__((vector_size(16)));
typedef double d2 __attribute__((vector_size(16)));
typedef s32 i4 __attribute__((vector_size(16)));
typedef u32 u4 __attribute__((vector_size(16)));
typedef u16 h8 __attribute__((vector_size(16)));
typedef u8 b16 __attribute__((vector_size(16)));
typedef float f8 __attribute__((vector_size(32)));
typedef double d4 __attribute__((vector_size(32)));
typedef s32 i8 __attribute__((vector_size(32)));
typedef struct { f4 row[4]; } Matrix;

API f4 compute_transform(const Matrix* m, f4 v) {
    return m->row[0] * __builtin_shufflevector(v, v, 0, 0, 0, 0) + m->row[1] * __builtin_shufflevector(v, v, 1, 1, 1, 1)
         + m->row[2] * __builtin_shufflevector(v, v, 2, 2, 2, 2) + m->row[3] * __builtin_shufflevector(v, v, 3, 3, 3, 3);
}
API Matrix compute_transpose(Matrix m) {
    const f4 a = __builtin_shufflevector(m.row[0], m.row[1], 0, 4, 1, 5), b = __builtin_shufflevector(m.row[2], m.row[3], 0, 4, 1, 5);
    const f4 c = __builtin_shufflevector(m.row[0], m.row[1], 2, 6, 3, 7), d = __builtin_shufflevector(m.row[2], m.row[3], 2, 6, 3, 7);
    const Matrix r = {{__builtin_shufflevector(a, b, 0, 1, 4, 5), __builtin_shufflevector(a, b, 2, 3, 6, 7),
                       __builtin_shufflevector(c, d, 0, 1, 4, 5), __builtin_shufflevector(c, d, 2, 3, 6, 7)}};
    return r;
}
API f8 compute_wide(f8 a, f8 b, i8 by) {               // 32 bytes: a register on PlayStation 4, a pointer to one on Windows without AVX
    const i8 mask = a < b, chosen = (mask & (i8)a) | (~mask & (i8)b);
    const f8 turned = __builtin_shufflevector(a, b, 7, 14, 5, 12, 3, 10, 1, 8);
    return (f8)chosen * turned - __builtin_convertvector(by, f8);
}
API d4 compute_wide_double(d4 a, d2 b) { return a / (__builtin_shufflevector(b, b, 0, 1, 0, 1) + 9.0) + __builtin_shufflevector(a, a, 3, 2, 1, 0); }
API i4 compute_integers(i4 a, i4 b, h8 c, b16 d) {
    const h8 e = (h8)a * c + ((h8)b >> 3);
    const b16 f = (b16)e + (d ^ __builtin_shufflevector(d, d, 15, 14, 13, 12, 11, 10, 9, 8, 7, 6, 5, 4, 3, 2, 1, 0));
    const u4 g = (u4)f + ((u4)a << 5) - (u4)(b >> 7);
    return ((i4)g > a) ^ (i4)g ^ (i4)((u4)a * (u4)b);
}
void compute_vectors(void) {
    u64 h = 0;
    Matrix m;
    for (int i = 0; i < 4; ++i) for (int k = 0; k < 4; ++k) m.row[i][k] = small_float();
    f4 v = {1, 2, 3, 4};
    d4 w = {1.5, -2.5, 1000, 0.0625};
    f8 wide = {1, 2, 3, 4, 5, 6, 7, 8};
    i4 p = {1, 2, 3, 4}, q = {-5, 60000, 7, 0x12345678};
    for (int i = 0; i < 100; ++i) {
        const u64 r = next(), s = next();
        v = compute_transform(&m, v) / 4096.0f + (float)(i + 1);
        m = compute_transpose(m);
        const i8 by = {i, (s32)(r & 255), 3, -i, (s32)(s & 1023), 7, 8, 9};
        wide = compute_wide(wide, wide / 3.0f + 1.0f, by) / 4096.0f + 2.0f;
        const d2 half = {(double)(r & 0xFFFF), 5.0};
        w = compute_wide_double(w, half) * 0.5;
        const h8 c = {(u16)r, (u16)(r >> 16), (u16)(r >> 32), (u16)(r >> 48), (u16)s, 1, 2, 3};
        p = compute_integers(p, q, c, (b16)c);
        q = p ^ (i4){i, 1, 2, 3};
        h = mix(h, compute_hash(&v, sizeof v)); h = mix(h, compute_hash(&wide, sizeof wide)); h = mix(h, compute_hash(&w, sizeof w));
        h = mix(h, compute_hash(&p, sizeof p)); h = mix(h, compute_hash(&m, sizeof m));
    }
    put("vectors", h);
}
void compute_floats(void) { conversions(); scalars(); arrays(); }
