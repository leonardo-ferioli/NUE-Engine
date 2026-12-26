// Four float lanes for the small transforms of the module: SSE2, NEON or plain C++, chosen at compile time.
#pragma once
#include <cstdint>

#if defined(__SSE2__) || defined(_M_X64) || (defined(_M_IX86_FP) && _M_IX86_FP >= 2)
#define NUEA_SIMD_SSE2 1
#include <emmintrin.h>
#elif defined(__ARM_NEON) || defined(__aarch64__) || defined(_M_ARM64)
#define NUEA_SIMD_NEON 1
#include <arm_neon.h>
#endif

namespace nuea {

#if defined(NUEA_SIMD_SSE2)
using f32x4 = __m128;
inline f32x4 v_load(const float* p) { return _mm_loadu_ps(p); }
inline void v_store(float* p, f32x4 a) { _mm_storeu_ps(p, a); }
inline f32x4 v_set1(float a) { return _mm_set1_ps(a); }
inline f32x4 v_add(f32x4 a, f32x4 b) { return _mm_add_ps(a, b); }
inline f32x4 v_sub(f32x4 a, f32x4 b) { return _mm_sub_ps(a, b); }
inline f32x4 v_mul(f32x4 a, f32x4 b) { return _mm_mul_ps(a, b); }
inline f32x4 v_madd(f32x4 a, f32x4 b, f32x4 c) { return _mm_add_ps(_mm_mul_ps(b, c), a); }      // a + b * c
inline f32x4 v_msub(f32x4 a, f32x4 b, f32x4 c) { return _mm_sub_ps(a, _mm_mul_ps(b, c)); }      // a - b * c
inline f32x4 v_rev(f32x4 a) { return _mm_shuffle_ps(a, a, _MM_SHUFFLE(0, 1, 2, 3)); }
inline f32x4 v_neg(f32x4 a) { return _mm_xor_ps(a, _mm_set1_ps(-0.0f)); }
inline f32x4 v_twice_lo(f32x4 a) { return _mm_unpacklo_ps(a, a); }                              // a0 a0 a1 a1
inline f32x4 v_twice_hi(f32x4 a) { return _mm_unpackhi_ps(a, a); }                              // a2 a2 a3 a3
inline f32x4 v_even(const float* p) { return _mm_shuffle_ps(_mm_loadu_ps(p), _mm_loadu_ps(p + 4), _MM_SHUFFLE(2, 0, 2, 0)); }                 // p0 p2 p4 p6
inline f32x4 v_odd_rev(const float* p) { return _mm_shuffle_ps(_mm_loadu_ps(p + 4), _mm_loadu_ps(p), _MM_SHUFFLE(1, 3, 1, 3)); }              // p7 p5 p3 p1
inline void v_store2(float* p, f32x4 even, f32x4 odd) { _mm_storeu_ps(p, _mm_unpacklo_ps(even, odd)); _mm_storeu_ps(p + 4, _mm_unpackhi_ps(even, odd)); }
inline void v_store4(float* p, f32x4 a, f32x4 b, f32x4 c, f32x4 d) {                            // p = a0 b0 c0 d0 a1 b1 ...
    _MM_TRANSPOSE4_PS(a, b, c, d);
    _mm_storeu_ps(p, a); _mm_storeu_ps(p + 4, b); _mm_storeu_ps(p + 8, c); _mm_storeu_ps(p + 12, d);
}
#elif defined(NUEA_SIMD_NEON)
using f32x4 = float32x4_t;
inline f32x4 v_load(const float* p) { return vld1q_f32(p); }
inline void v_store(float* p, f32x4 a) { vst1q_f32(p, a); }
inline f32x4 v_set1(float a) { return vdupq_n_f32(a); }
inline f32x4 v_add(f32x4 a, f32x4 b) { return vaddq_f32(a, b); }
inline f32x4 v_sub(f32x4 a, f32x4 b) { return vsubq_f32(a, b); }
inline f32x4 v_mul(f32x4 a, f32x4 b) { return vmulq_f32(a, b); }
#if defined(__aarch64__) || defined(_M_ARM64)
inline f32x4 v_madd(f32x4 a, f32x4 b, f32x4 c) { return vfmaq_f32(a, b, c); }
inline f32x4 v_msub(f32x4 a, f32x4 b, f32x4 c) { return vfmsq_f32(a, b, c); }
#else
inline f32x4 v_madd(f32x4 a, f32x4 b, f32x4 c) { return vmlaq_f32(a, b, c); }
inline f32x4 v_msub(f32x4 a, f32x4 b, f32x4 c) { return vmlsq_f32(a, b, c); }
#endif
inline f32x4 v_rev(f32x4 a) { const float32x4_t r = vrev64q_f32(a); return vcombine_f32(vget_high_f32(r), vget_low_f32(r)); }
inline f32x4 v_neg(f32x4 a) { return vnegq_f32(a); }
inline f32x4 v_twice_lo(f32x4 a) { return vzipq_f32(a, a).val[0]; }                            // a0 a0 a1 a1
inline f32x4 v_twice_hi(f32x4 a) { return vzipq_f32(a, a).val[1]; }                            // a2 a2 a3 a3
inline f32x4 v_even(const float* p) { return vuzpq_f32(vld1q_f32(p), vld1q_f32(p + 4)).val[0]; }                         // p0 p2 p4 p6
inline f32x4 v_odd_rev(const float* p) { return vrev64q_f32(vuzpq_f32(vld1q_f32(p + 4), vld1q_f32(p)).val[1]); }         // p7 p5 p3 p1
inline void v_store2(float* p, f32x4 even, f32x4 odd) { float32x4x2_t t; t.val[0] = even; t.val[1] = odd; vst2q_f32(p, t); }
inline void v_store4(float* p, f32x4 a, f32x4 b, f32x4 c, f32x4 d) {
    float32x4x4_t t; t.val[0] = a; t.val[1] = b; t.val[2] = c; t.val[3] = d;
    vst4q_f32(p, t);
}
#else
struct f32x4 { float v[4]; };
inline f32x4 v_load(const float* p) { return {{p[0], p[1], p[2], p[3]}}; }
inline void v_store(float* p, f32x4 a) { for (int i = 0; i < 4; ++i) p[i] = a.v[i]; }
inline f32x4 v_set1(float a) { return {{a, a, a, a}}; }
inline f32x4 v_add(f32x4 a, f32x4 b) { for (int i = 0; i < 4; ++i) a.v[i] += b.v[i]; return a; }
inline f32x4 v_sub(f32x4 a, f32x4 b) { for (int i = 0; i < 4; ++i) a.v[i] -= b.v[i]; return a; }
inline f32x4 v_mul(f32x4 a, f32x4 b) { for (int i = 0; i < 4; ++i) a.v[i] *= b.v[i]; return a; }
inline f32x4 v_madd(f32x4 a, f32x4 b, f32x4 c) { return v_add(a, v_mul(b, c)); }
inline f32x4 v_msub(f32x4 a, f32x4 b, f32x4 c) { return v_sub(a, v_mul(b, c)); }
inline f32x4 v_rev(f32x4 a) { return {{a.v[3], a.v[2], a.v[1], a.v[0]}}; }
inline f32x4 v_neg(f32x4 a) { return {{-a.v[0], -a.v[1], -a.v[2], -a.v[3]}}; }
inline f32x4 v_twice_lo(f32x4 a) { return {{a.v[0], a.v[0], a.v[1], a.v[1]}}; }
inline f32x4 v_twice_hi(f32x4 a) { return {{a.v[2], a.v[2], a.v[3], a.v[3]}}; }
inline f32x4 v_even(const float* p) { return {{p[0], p[2], p[4], p[6]}}; }
inline f32x4 v_odd_rev(const float* p) { return {{p[7], p[5], p[3], p[1]}}; }
inline void v_store2(float* p, f32x4 even, f32x4 odd) { for (int i = 0; i < 4; ++i) { p[2 * i] = even.v[i]; p[2 * i + 1] = odd.v[i]; } }
inline void v_store4(float* p, f32x4 a, f32x4 b, f32x4 c, f32x4 d) {
    for (int i = 0; i < 4; ++i) { p[4 * i] = a.v[i]; p[4 * i + 1] = b.v[i]; p[4 * i + 2] = c.v[i]; p[4 * i + 3] = d.v[i]; }
}
#endif

}  // namespace nuea
