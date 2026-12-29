// Loops over arrays: with -O2 the compiler turns them into Advanced SIMD, with -O0 and -Oz it does not. The answers are the same.
#include "subject.hpp"

namespace {

constexpr uint32_t kCount = 203;                                                        // no multiple of a vector: there is a rest
struct Arrays {
    uint8_t a[kCount], b[kCount], r[kCount];
    int8_t sa[kCount], sr[kCount];
    int16_t h[kCount], g[kCount], hr[kCount];
    uint16_t uh[kCount];
    int32_t w[kCount], v[kCount], wr[kCount];
    uint32_t uw[kCount];
    int64_t l[kCount], lr[kCount];
    float f[kCount], e[kCount], fr[kCount];
    double d[kCount], dr[kCount];
    uint8_t rgb[kCount * 3], rgba[kCount * 4];
};

#define EACH for (uint32_t n = 0; n < kCount; ++n)
NOINLINE void saturate(Arrays& x) {                                                     // uqadd, uqsub, sqadd and the like
    EACH { const uint32_t s = x.a[n] + x.b[n]; x.r[n] = uint8_t(s > 255 ? 255 : s); }
    EACH { const int32_t s = x.h[n] + x.g[n]; x.hr[n] = int16_t(s > 32767 ? 32767 : s < -32768 ? -32768 : s); }
    EACH x.sr[n] = int8_t(x.w[n] > 127 ? 127 : x.w[n] < -128 ? -128 : x.w[n]);
}
NOINLINE void blend(Arrays& x, uint32_t alpha) { EACH x.r[n] = uint8_t((x.a[n] * alpha + x.b[n] * (255 - alpha) + 127) / 255); }
NOINLINE void average(Arrays& x) { EACH x.r[n] = uint8_t((x.a[n] + x.b[n] + 1) >> 1); }
NOINLINE uint32_t difference(const Arrays& x) { uint32_t s = 0; EACH { const int32_t d = int32_t(x.a[n]) - x.b[n]; s += uint32_t(d < 0 ? -d : d); } return s; }
NOINLINE int64_t dot(const Arrays& x) { int64_t s = 0; EACH s += int32_t(x.h[n]) * x.g[n]; return s; }
NOINLINE int32_t least(const Arrays& x) { int32_t s = x.w[0]; EACH s = x.w[n] < s ? x.w[n] : s; return s; }
NOINLINE uint32_t most(const Arrays& x) { uint32_t s = 0; EACH s = x.uw[n] > s ? x.uw[n] : s; return s; }
NOINLINE uint32_t bits(const Arrays& x) { uint32_t s = 0; EACH s += uint32_t(__builtin_popcount(x.uw[n])); return s; }
NOINLINE uint32_t larger(const Arrays& x) { uint32_t s = 0; EACH s += x.w[n] > x.v[n]; return s; }
NOINLINE void mix(Arrays& x, int32_t gain) {                                            // sound: a product, a shift, and the limits of 16 bits
    EACH { const int32_t s = x.g[n] + ((x.h[n] * gain) >> 15); x.hr[n] = int16_t(s > 32767 ? 32767 : s < -32768 ? -32768 : s); }
}
NOINLINE void widths(Arrays& x) {
    EACH x.wr[n] = x.sa[n] * 3 + x.h[n];
    EACH x.lr[n] = int64_t(x.w[n]) * x.v[n] + x.l[n];
    EACH x.hr[n] = int16_t(x.w[n] >> 7);
    EACH x.uw[n] = uint32_t(x.uh[n]) * 65537u >> 3;
}
NOINLINE void by_masks(Arrays& x) {
    EACH x.wr[n] = x.w[n] > 100 ? x.v[n] : x.w[n] & x.v[n];
    EACH x.r[n] = x.a[n] == x.b[n] ? 1 : x.a[n] ^ 0x3C;
    EACH x.sr[n] = int8_t(x.a[n] >= 'a' && x.a[n] <= 'z' ? x.a[n] - 32 : x.a[n]);
}
NOINLINE void colours(Arrays& x) {                                                      // ld3 and st4
    EACH { x.rgba[n * 4] = x.rgb[n * 3 + 2]; x.rgba[n * 4 + 1] = x.rgb[n * 3 + 1]; x.rgba[n * 4 + 2] = x.rgb[n * 3]; x.rgba[n * 4 + 3] = 255; }
}
NOINLINE void grey(Arrays& x) { EACH x.r[n] = uint8_t((x.rgba[n * 4] * 77 + x.rgba[n * 4 + 1] * 150 + x.rgba[n * 4 + 2] * 29) >> 8); }
NOINLINE void backwards(Arrays& x) { EACH x.wr[n] = x.w[kCount - 1 - n]; EACH x.r[n] = x.a[kCount - 1 - n]; }
NOINLINE void floats(Arrays& x, float k) {
    EACH x.fr[n] = x.f[n] * k + x.e[n];
    EACH x.f[n] = x.fr[n] < 0 ? -x.fr[n] : x.fr[n] * 0.5f;
    EACH x.dr[n] = double(x.f[n]) / (x.d[n] * x.d[n] + 1);
    EACH x.wr[n] = int32_t(x.e[n] * 256.0f);
    EACH x.fr[n] = float(x.h[n]) * (1.0f / 32768.0f);
    EACH x.d[n] = __builtin_sqrt(x.d[n] * x.d[n] + 2.0);
}
NOINLINE void filter(Arrays& x) {                                                       // each result needs the one before it: this one stays as it is
    float low = 0, band = 0;
    EACH { low += band * 0.1f; const float high = x.fr[n] - low - band * 0.7f; band += high * 0.1f; x.e[n] = low; }
}

template <class T> uint64_t of(const T (&v)[kCount]) {
    Sum s;
    EACH if constexpr (T(0.5) != 0) s.add(double(v[n])); else s.add(uint64_t(int64_t(v[n])));
    return s.value;
}

}  // namespace

SUBJECT(loops) {
    static Arrays x;
    Random random(3);
    EACH {
        const uint32_t q = random.next(), r = random.next();
        x.a[n] = uint8_t(q), x.b[n] = n % 9 ? uint8_t(q >> 8) : uint8_t(q), x.sa[n] = int8_t(q >> 16), x.uh[n] = uint16_t(r);
        x.h[n] = int16_t(q >> 16), x.g[n] = int16_t(r >> 16), x.w[n] = int32_t(q) >> (n & 31), x.v[n] = int32_t(r) >> (r & 31), x.uw[n] = r, x.l[n] = int64_t(random.next64()) >> 20;
        x.f[n] = float(int32_t(q)) * 1e-8f, x.e[n] = float(int32_t(r)) * 1e-6f, x.d[n] = double(int32_t(q ^ r)) * 1e-7;
        x.rgb[n * 3] = uint8_t(q), x.rgb[n * 3 + 1] = uint8_t(r), x.rgb[n * 3 + 2] = uint8_t(q >> 8);
    }
    saturate(x);
    say("saturate %lx %lx %lx\n", of(x.r), of(x.hr), of(x.sr));
    blend(x, hidden(77u));
    say("blend %lx", of(x.r));
    average(x);
    say(", average %lx, difference %u, dot %ld\n", of(x.r), difference(x), dot(x));
    say("least %d, most %u, bits %u, larger %u\n", least(x), most(x), bits(x), larger(x));
    mix(x, hidden(23170));
    say("mix %lx\n", of(x.hr));
    widths(x);
    say("widths %lx %lx %lx %lx\n", of(x.wr), of(x.lr), of(x.hr), of(x.uw));
    by_masks(x);
    say("masks %lx %lx %lx\n", of(x.wr), of(x.r), of(x.sr));
    colours(x);
    grey(x);
    say("colours %lx\n", of(x.r));
    backwards(x);
    say("backwards %lx %lx\n", of(x.wr), of(x.r));
    floats(x, hidden(1.7f));
    filter(x);
    say("floats %lx %lx %lx %lx %lx %lx\n", of(x.f), of(x.e), of(x.fr), of(x.d), of(x.dr), of(x.wr));
}
