// The product of two polynomials over one bit, which pclmulqdq calculates: a multiplication whose sums do not carry (nue_legacy/x64/x64_system.h).
#include "nue_legacy/x64/x64_context.h"

#if defined(__x86_64__)
#include <wmmintrin.h>
#elif defined(__aarch64__)
#include <arm_neon.h>
#endif

namespace {

// Four bits of b at a time, from the top: sixteen multiples of a, of up to 67 bits.
void portable(V256& d, uint64_t a, uint64_t b) {
    uint64_t low[16] = {}, high[16] = {};
    for (unsigned i = 1; i < 16; ++i) {
        const unsigned half = i >> 1;                  // the multiple of half as much, one place up, and a itself if i is odd
        low[i] = low[half] << 1 ^ (i & 1 ? a : 0);
        high[i] = high[half] << 1 | low[half] >> 63;
    }
    uint64_t l = 0, h = 0;
    for (int at = 60; at >= 0; at -= 4) {
        const unsigned digit = unsigned(b >> at & 15);
        h = (h << 4 | l >> 60) ^ high[digit];
        l = l << 4 ^ low[digit];
    }
    d.q[0] = l;
    d.q[1] = h;
}

#if defined(__x86_64__)
#define NUE_CLMUL_HOST 1
__attribute__((target("pclmul"))) void host(V256& d, uint64_t a, uint64_t b) {
    _mm_storeu_si128(reinterpret_cast<__m128i*>(d.b), _mm_clmulepi64_si128(_mm_cvtsi64_si128(static_cast<long long>(a)), _mm_cvtsi64_si128(static_cast<long long>(b)), 0));
}
#elif defined(__aarch64__) && (defined(__GNUC__) || defined(__clang__))
#define NUE_CLMUL_HOST 1
void host(V256& d, uint64_t a, uint64_t b) {           // in assembly, as in aes.cpp
    uint8x16_t r;
    __asm__(".arch_extension aes\n\tpmull %0.1q, %1.1d, %2.1d" : "=w"(r) : "w"(vdupq_n_u64(a)), "w"(vdupq_n_u64(b)));
    vst1q_u8(d.b, r);
}
#endif

}  // namespace

void x64_clmul(V256& d, uint64_t a, uint64_t b) {
#if defined(NUE_CLMUL_HOST)
    if (x64_host_crypto) { host(d, a, b); return; }
#endif
    portable(d, a, b);
}
