// Advanced SIMD on purpose. The first half is written with the vectors of the compiler, which it puts into instructions for each processor; the second half with the
// instructions by name, and beside them, for this machine, loops that do what the manual says.
#include "subject.hpp"
#if defined(SUBJECT_GUEST)
#include <arm_neon.h>
#endif

namespace {

typedef uint8_t U8 __attribute__((vector_size(16)));
typedef int8_t S8 __attribute__((vector_size(16)));
typedef uint16_t U16 __attribute__((vector_size(16)));
typedef int16_t S16 __attribute__((vector_size(16)));
typedef uint32_t U32 __attribute__((vector_size(16)));
typedef int32_t S32 __attribute__((vector_size(16)));
typedef uint64_t U64 __attribute__((vector_size(16)));
typedef int64_t S64 __attribute__((vector_size(16)));
typedef float F32 __attribute__((vector_size(16)));
typedef double F64 __attribute__((vector_size(16)));
typedef uint8_t U8x8 __attribute__((vector_size(8)));
typedef uint16_t U16x4 __attribute__((vector_size(8)));
typedef float F32x2 __attribute__((vector_size(8)));

template <class To, class From> To as(From v) {
    static_assert(sizeof(To) == sizeof(From));
    To r;
    __builtin_memcpy(&r, &v, sizeof r);
    return r;
}
template <class V> void add(Sum& s, V v) {
    using Lane = decltype(v[0] + v[0]);
    for (uint32_t n = 0; n < sizeof v / sizeof v[0]; ++n) if constexpr (Lane(0.5) != 0) s.add(double(v[n])); else s.add(uint64_t(v[n]));
}

// ---- lanes that change their places: zip, uzp, trn, rev, ext, dup, ins, tbl
NOINLINE U8 zip_low(U8 a, U8 b) { return __builtin_shufflevector(a, b, 0, 16, 1, 17, 2, 18, 3, 19, 4, 20, 5, 21, 6, 22, 7, 23); }
NOINLINE U16 zip_high(U16 a, U16 b) { return __builtin_shufflevector(a, b, 4, 12, 5, 13, 6, 14, 7, 15); }
NOINLINE U8 every_second(U8 a, U8 b) { return __builtin_shufflevector(a, b, 0, 2, 4, 6, 8, 10, 12, 14, 16, 18, 20, 22, 24, 26, 28, 30); }
NOINLINE U32 every_other(U32 a, U32 b) { return __builtin_shufflevector(a, b, 1, 3, 5, 7); }
NOINLINE U16 across(U16 a, U16 b) { return __builtin_shufflevector(a, b, 0, 8, 2, 10, 4, 12, 6, 14); }
NOINLINE U8 turned(U8 a) { return __builtin_shufflevector(a, a, 7, 6, 5, 4, 3, 2, 1, 0, 15, 14, 13, 12, 11, 10, 9, 8); }
NOINLINE U8 between(U8 a, U8 b) { return __builtin_shufflevector(a, b, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20); }
NOINLINE U32 one_of(U32 a) { return __builtin_shufflevector(a, a, 2, 2, 2, 2); }
NOINLINE U8 no_order(U8 a, U8 b) { return __builtin_shufflevector(a, b, 3, 17, 0, 30, 11, 5, 5, 22, 9, 14, 28, 1, 0, 19, 7, 12); }
NOINLINE U32 put(U32 a, uint32_t v) { a[1] = v; a[3] ^= a[0]; return a; }
NOINLINE uint32_t take(U16 a, U8 b) { return a[5] * 65536u + uint32_t(int32_t(int8_t(b[13]))); }

// ---- arithmetic, comparisons that give masks, a choice by them
NOINLINE U8 bytes(U8 a, U8 b) { return (a + b) * a - (b ^ (a & U8(~b))); }
NOINLINE U16 halves(U16 a, U16 b) { return a * b + (a >> 3) - (b << 5); }
NOINLINE U32 words(U32 a, U32 b) { return a * b + (a >> (b & 31)) + (b << (a & 31)); }
NOINLINE S32 with_sign(S32 a, S32 b) { return (a >> 7) ^ (b >> 31) ^ (a >> (b & 31)); }
NOINLINE U64 longs(U64 a, U64 b) { return a + b - (a >> 13) + (b << 7) + (a ^ b); }
template <class M, class V> NOINLINE V choose(M mask, V a, V b) { return as<V>((as<M>(a) & mask) | (as<M>(b) & ~mask)); }
NOINLINE S8 larger(S8 a, S8 b) { return choose(S8(a > b), a, b); }
NOINLINE U16 smaller(U16 a, U16 b) { return choose(S16(a < b), a, b); }
NOINLINE U32 at_least(U32 a, U32 b) { return U32(a >= b) & 7; }
NOINLINE S64 equal(S64 a, S64 b) { return S64(a == b) | S64(a < 0); }

// ---- floating point
NOINLINE F32 single(F32 a, F32 b) { return a * b + a - b / (a * a + 1.0f); }
NOINLINE F64 twice(F64 a, F64 b) { return a * b - a + b / (a * a + 2.0); }
NOINLINE S32 less(F32 a, F32 b) { return S32(a < b) - S32(a == b); }
NOINLINE F32 from_words(S32 a) { return __builtin_convertvector(a, F32); }
NOINLINE S32 to_words(F32 a) { return __builtin_convertvector(a, S32); }
NOINLINE F32x2 narrowed(F64 a) { return __builtin_convertvector(a, F32x2); }
NOINLINE U16 widened(U8x8 a) { return __builtin_convertvector(a, U16); }
NOINLINE U16x4 narrow(U32 a) { return __builtin_convertvector(a, U16x4); }
struct Matrix { F32 column[4]; };
NOINLINE Matrix product(const Matrix& a, const Matrix& b) {
    Matrix r;
    for (int n = 0; n < 4; ++n) {
        const F32 c = b.column[n];
        r.column[n] = a.column[0] * c[0] + a.column[1] * c[1] + a.column[2] * c[2] + a.column[3] * c[3];
    }
    return r;
}
struct Four { F32 a, b, c, d; };                                                        // travels in v0 to v3, there and back
NOINLINE Four turn(Four x) {
    const F32 p = __builtin_shufflevector(x.a, x.b, 0, 4, 1, 5), q = __builtin_shufflevector(x.a, x.b, 2, 6, 3, 7), r = __builtin_shufflevector(x.c, x.d, 0, 4, 1, 5),
              s = __builtin_shufflevector(x.c, x.d, 2, 6, 3, 7);
    return {__builtin_shufflevector(p, r, 0, 1, 4, 5), __builtin_shufflevector(p, r, 2, 3, 6, 7), __builtin_shufflevector(q, s, 0, 1, 4, 5), __builtin_shufflevector(q, s, 2, 3, 6, 7)};
}

// ---- instructions by name
[[maybe_unused]] int32_t limited(int64_t v, int32_t least, int32_t most) { return int32_t(v < least ? least : v > most ? most : v); }
#if defined(SUBJECT_GUEST)
NOINLINE void look_up(const uint8_t* table, const uint8_t* index, uint8_t* to) { vst1q_u8(to, vqtbl2q_u8(vld1q_u8_x2(table), vld1q_u8(index))); }
NOINLINE void look_up_or(const uint8_t* table, const uint8_t* index, uint8_t* to) { vst1q_u8(to, vqtbx4q_u8(vld1q_u8(to), vld1q_u8_x4(table), vld1q_u8(index))); }
NOINLINE void three(const uint8_t* from, uint8_t* to) { uint8x16x3_t v = vld3q_u8(from); v.val[1] = veorq_u8(v.val[0], v.val[2]); vst3q_u8(to, v); }
NOINLINE void four(const uint16_t* from, uint16_t* to) { uint16x8x4_t v = vld4q_u16(from); const uint16x8_t t = v.val[0]; v.val[0] = v.val[3]; v.val[3] = t; vst4q_u16(to, v); }
NOINLINE void scaled(const int16_t* a, const int16_t* b, int16_t* to) { vst1q_s16(to, vqrdmulhq_s16(vld1q_s16(a), vld1q_s16(b))); }
NOINLINE void scaled_wide(const int32_t* a, const int32_t* b, int32_t* to) { vst1q_s32(to, vqdmulhq_lane_s32(vld1q_s32(a), vld1_s32(b), 1)); }
NOINLINE void limits(const int16_t* a, const int16_t* b, uint8_t* to) { vst1q_u8(to, vcombine_u8(vqmovun_s16(vld1q_s16(a)), vqrshrun_n_s16(vld1q_s16(b), 4))); }
NOINLINE void pairs(const uint8_t* a, uint16_t* to) { vst1q_u16(to, vpadalq_u8(vld1q_u16(to), vld1q_u8(a))); }
NOINLINE void rounded(const uint32_t* a, uint16_t* to) { vst1_u16(to, vrshrn_n_u32(vld1q_u32(a), 9)); }
NOINLINE void at_once(const uint8_t* a, const uint8_t* b, uint16_t* to) { vst1q_u16(to, vmlal_high_u8(vabdl_u8(vld1_u8(a), vld1_u8(b)), vld1q_u8(a), vld1q_u8(b))); }
NOINLINE uint32_t all_lanes(const uint8_t* a) { const uint8x16_t v = vld1q_u8(a); return uint32_t(vaddlvq_u8(v)) << 16 | uint32_t(vmaxvq_u8(v)) << 8 | vminvq_u8(v); }
NOINLINE void counted(const uint8_t* a, uint8_t* to) { vst1q_u8(to, vaddq_u8(vcntq_u8(vld1q_u8(a)), vrbitq_u8(vld1q_u8(a)))); }
NOINLINE void sum_of_products(const float* a, const float* b, float* to) { vst1q_f32(to, vfmaq_laneq_f32(vld1q_f32(to), vld1q_f32(a), vld1q_f32(b), 2)); }
NOINLINE void nearest(const float* a, int32_t* to) { vst1q_s32(to, vcvtnq_s32_f32(vld1q_f32(a))); }
#else
void look_up(const uint8_t* table, const uint8_t* index, uint8_t* to) { for (int n = 0; n < 16; ++n) to[n] = index[n] < 32 ? table[index[n]] : 0; }
void look_up_or(const uint8_t* table, const uint8_t* index, uint8_t* to) { for (int n = 0; n < 16; ++n) if (index[n] < 64) to[n] = table[index[n]]; }
void three(const uint8_t* from, uint8_t* to) { for (int n = 0; n < 16; ++n) to[n * 3] = from[n * 3], to[n * 3 + 1] = from[n * 3] ^ from[n * 3 + 2], to[n * 3 + 2] = from[n * 3 + 2]; }
void four(const uint16_t* from, uint16_t* to) { for (int n = 0; n < 8; ++n) to[n * 4] = from[n * 4 + 3], to[n * 4 + 1] = from[n * 4 + 1], to[n * 4 + 2] = from[n * 4 + 2], to[n * 4 + 3] = from[n * 4]; }
void scaled(const int16_t* a, const int16_t* b, int16_t* to) { for (int n = 0; n < 8; ++n) to[n] = int16_t(limited((int64_t(a[n]) * b[n] * 2 + 0x8000) >> 16, -32768, 32767)); }
void scaled_wide(const int32_t* a, const int32_t* b, int32_t* to) { for (int n = 0; n < 4; ++n) to[n] = a[n] == INT32_MIN && b[1] == INT32_MIN ? INT32_MAX : int32_t(int64_t(a[n]) * b[1] >> 31); }
void limits(const int16_t* a, const int16_t* b, uint8_t* to) { for (int n = 0; n < 8; ++n) to[n] = uint8_t(limited(a[n], 0, 255)), to[n + 8] = uint8_t(limited((b[n] + 8) >> 4, 0, 255)); }
void pairs(const uint8_t* a, uint16_t* to) { for (int n = 0; n < 8; ++n) to[n] = uint16_t(to[n] + a[n * 2] + a[n * 2 + 1]); }
void rounded(const uint32_t* a, uint16_t* to) { for (int n = 0; n < 4; ++n) to[n] = uint16_t((uint64_t(a[n]) + 256) >> 9); }
void at_once(const uint8_t* a, const uint8_t* b, uint16_t* to) { for (int n = 0; n < 8; ++n) to[n] = uint16_t((a[n] > b[n] ? a[n] - b[n] : b[n] - a[n]) + a[n + 8] * b[n + 8]); }
uint32_t all_lanes(const uint8_t* a) { uint32_t s = 0, most = 0, least = 255; for (int n = 0; n < 16; ++n) s += a[n], most = a[n] > most ? a[n] : most, least = a[n] < least ? a[n] : least; return s << 16 | most << 8 | least; }
void counted(const uint8_t* a, uint8_t* to) { for (int n = 0; n < 16; ++n) to[n] = uint8_t(__builtin_popcount(a[n]) + __builtin_bitreverse8(a[n])); }
void sum_of_products(const float* a, const float* b, float* to) { for (int n = 0; n < 4; ++n) to[n] = __builtin_fmaf(a[n], b[2], to[n]); }
void nearest(const float* a, int32_t* to) { for (int n = 0; n < 4; ++n) to[n] = int32_t(__builtin_rintf(a[n])); }
#endif

template <class V> V random_vector(Random& r) { return as<V>(U64{r.next64(), r.next64()}); }

}  // namespace

SUBJECT(vectors) {
    Random random(17);
    Sum places, whole, masks, real, widths, named;
    for (int round = 0; round < 100; ++round) {
        const U8 a = random_vector<U8>(random), b = random_vector<U8>(random);
        add(places, zip_low(a, b));
        add(places, zip_high(as<U16>(a), as<U16>(b)));
        add(places, every_second(a, b));
        add(places, every_other(as<U32>(a), as<U32>(b)));
        add(places, across(as<U16>(a), as<U16>(b)));
        add(places, turned(a));
        add(places, between(a, b));
        add(places, one_of(as<U32>(a)));
        add(places, no_order(a, b));
        add(places, put(as<U32>(a), uint32_t(round)));
        places.add(uint64_t(take(as<U16>(a), b)));
        add(whole, bytes(a, b));
        add(whole, halves(as<U16>(a), as<U16>(b)));
        add(whole, words(as<U32>(a), as<U32>(b)));
        add(whole, with_sign(as<S32>(a), as<S32>(b)));
        add(whole, longs(as<U64>(a), as<U64>(b)));
        add(masks, larger(as<S8>(a), as<S8>(b)));
        add(masks, smaller(as<U16>(a), as<U16>(b)));
        add(masks, at_least(as<U32>(a), as<U32>(b)));
        add(masks, equal(as<S64>(a), round % 3 ? as<S64>(b) : as<S64>(a)));

        const F32 f = from_words(as<S32>(a)) * 1e-8f, g = from_words(as<S32>(b)) * 3e-9f;
        const F64 d = {double(f[0]), double(g[1])}, e = {double(g[2]), double(f[3])};
        add(real, single(f, g));
        add(real, twice(d, e));
        add(real, less(f, g));
        add(real, to_words(f * 100.0f));
        add(real, narrowed(d * 1.1));
        const Matrix m = product({{f, g, f * 2.0f, g + 1.0f}}, {{g, f, g * 0.5f, f - 1.0f}});
        for (const F32& column : m.column) add(real, column);
        const Four t = turn({f, g, f + g, f - g});
        add(real, t.a);
        add(real, t.b);
        add(real, t.c);
        add(real, t.d);
        add(widths, widened(as<U8x8>(uint64_t(random.next64()))));
        add(widths, narrow(as<U32>(b)));

        uint8_t from[64], small[64] = {};
        for (uint8_t& v : from) v = uint8_t(random.next());
        uint8_t index[16];
        for (int n = 0; n < 16; ++n) index[n] = from[n] & 0x5F;                         // some of them are behind the table
        look_up(from, index, small);
        look_up_or(from, index, small + 16);
        counted(from, small + 32);
        int16_t p[8], q[8];
        __builtin_memcpy(p, from, 16);
        __builtin_memcpy(q, from + 16, 16);
        if (round == 0) p[0] = q[0] = -32768;                                           // the only product that does not fit
        limits(p, q, small + 48);
        for (const uint8_t v : small) named.add(uint64_t(v));
        uint8_t colours[48];
        three(from, colours);
        for (const uint8_t v : colours) named.add(uint64_t(v));
        uint16_t half[32], other[32] = {};
        __builtin_memcpy(half, from, 64);
        four(half, other);
        for (const uint16_t v : other) named.add(uint64_t(v));
        pairs(from, half);
        at_once(from, from + 16, half + 8);
        uint32_t word[4];
        __builtin_memcpy(word, from + 32, 16);
        rounded(word, half + 16);
        for (const uint16_t v : half) named.add(uint64_t(v));
        int16_t scaled_to[8];
        scaled(p, q, scaled_to);
        for (const int16_t v : scaled_to) named.add(uint64_t(v));
        int32_t x[4], y[4], z[4];
        __builtin_memcpy(x, from, 16);
        __builtin_memcpy(y, from + 16, 16);
        if (round == 1) x[2] = y[1] = INT32_MIN;
        scaled_wide(x, y, z);
        for (const int32_t v : z) named.add(uint64_t(int64_t(v)));
        named.add(uint64_t(all_lanes(from)));
        float r[4] = {f[0], f[1], f[2], f[3]};
        const float s[4] = {g[0], g[1], g[2], g[3]}, u[4] = {f[3], g[3], f[1], 2.5f};
        sum_of_products(s, u, r);
        for (const float v : r) named.add(double(v));
        nearest(r, z);
        for (const int32_t v : z) named.add(uint64_t(int64_t(v)));
    }
    say("places %lx, whole numbers %lx, masks %lx\n", places.value, whole.value, masks.value);
    say("floating point %lx, widths %lx, by name %lx\n", real.value, widths.value, named.value);
}
