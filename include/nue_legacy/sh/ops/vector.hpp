// The four instructions of the SH-4 whose results are not what IEEE arithmetic gives: `fipr` (inner product), `ftrv` (matrix by vector), `fsca` (sine and cosine), `fsrra` (one over the square root). They all come out of
// one block of the chip that cuts bits off on the way, and MAME has an exact integer model of it (src/legacy/sh/third_party/sh4fpu, MIT). That model is what runs here, so the results are the same on every host and do
// not depend on the host's floating point mode, only on RM and DN of FPSCR. With PR set the four do nothing.
//
//   fipr(ctx, n, m)      n, m: the first register of the vector, 0, 4, 8 or 12. FVn is the second operand of the model: the two do not commute
//   ftrv(ctx, n)         XMTRX is the other bank (ctx.xf), column by column
//   fsca(ctx, n)         FRn is the sine and FR(n + 1) the cosine of FPUL * 2 pi / 65536
//   fsrra(ctx, n)
//
// `fipr_fast` and `ftrv_fast` add the products up in a double and round once, which is a few units in the last place away and several times faster. Generated code uses them when it is compiled with SH_FTRV_FAST; it is
// the port's choice, for a game whose picture does not show it. As the arithmetic of fpu.hpp they run in the guest's floating point mode.
#pragma once

#include "nue_legacy/sh/ops/fpu.hpp"

namespace nue::legacy::sh::ops::vector {

// ---- the model (src/legacy/sh/runtime/vector.cpp), on bit patterns
uint32_t inner_product(const uint32_t* m, const uint32_t* n, uint32_t fpscr);
void transform(const uint32_t* matrix, uint32_t* v, uint32_t fpscr);
uint32_t inverse_root(uint32_t x, uint32_t fpscr);
// The sines of all 65,536 angles, rounded as fpscr says. Computed the first time that somebody asks for this rounding, by whatever thread that is.
const uint32_t* sines(uint32_t fpscr);

// ---- the instructions
inline void fipr(Context& ctx, unsigned n, unsigned m) {
    if (ctx.fpscr & kFpscrPr) return;
    ctx.fr[n + 3] = inner_product(&ctx.fr[m], &ctx.fr[n], ctx.fpscr);
}
inline void ftrv(Context& ctx, unsigned n) {
    if (ctx.fpscr & kFpscrPr) return;
    transform(ctx.xf, &ctx.fr[n], ctx.fpscr);
}
inline void fsrra(Context& ctx, unsigned n) {
    if (ctx.fpscr & kFpscrPr) return;
    ctx.fr[n] = inverse_root(ctx.fr[n], ctx.fpscr);
}
inline void fsca(Context& ctx, unsigned n) {
    if (ctx.fpscr & kFpscrPr) return;
    const uint32_t* const sine = sines(ctx.fpscr);
    const uint32_t angle = ctx.fpul & 0xFFFF;                                  // the upper half of FPUL does not count
    ctx.fr[n] = sine[angle];
    ctx.fr[n + 1] = sine[(angle + 0x4000) & 0xFFFF];
}

// ---- fast forms. The product of two singles is exact in a double. The sum begins with + 0, so that one without anything in it is + 0 as the chip has it.
inline uint32_t fast_sum(const double* v, float a, float b, float c, float d) {
    double sum = 0.0 + v[0] * double(a);
    sum += v[1] * double(b);
    sum += v[2] * double(c);
    sum += v[3] * double(d);
    return fpu::single(float(sum));
}
inline void fipr_fast(Context& ctx, unsigned n, unsigned m) {
    if (ctx.fpscr & kFpscrPr) return;
    const uint32_t* const a = &ctx.fr[m];
    uint32_t* const b = &ctx.fr[n];
    const double v[4] = {double(fpu::to_float(a[0])), double(fpu::to_float(a[1])), double(fpu::to_float(a[2])), double(fpu::to_float(a[3]))};
    b[3] = fast_sum(v, fpu::to_float(b[0]), fpu::to_float(b[1]), fpu::to_float(b[2]), fpu::to_float(b[3]));
}
inline void ftrv_fast(Context& ctx, unsigned n) {
    if (ctx.fpscr & kFpscrPr) return;
    const uint32_t* const x = ctx.xf;
    uint32_t* const to = &ctx.fr[n];
    const double v[4] = {double(fpu::to_float(to[0])), double(fpu::to_float(to[1])), double(fpu::to_float(to[2])), double(fpu::to_float(to[3]))};
    for (unsigned i = 0; i < 4; ++i) to[i] = fast_sum(v, fpu::to_float(x[i]), fpu::to_float(x[i + 4]), fpu::to_float(x[i + 8]), fpu::to_float(x[i + 12]));
}

}  // namespace nue::legacy::sh::ops::vector

// ---- the words of generated code
#ifndef SH_FTRV
#ifdef SH_FTRV_FAST
#define SH_FIPR(n, m) (::nue::legacy::sh::ops::vector::fipr_fast(ctx, (n), (m)))
#define SH_FTRV(n) (::nue::legacy::sh::ops::vector::ftrv_fast(ctx, (n)))
#else
#define SH_FIPR(n, m) (::nue::legacy::sh::ops::vector::fipr(ctx, (n), (m)))
#define SH_FTRV(n) (::nue::legacy::sh::ops::vector::ftrv(ctx, (n)))
#endif
#endif
