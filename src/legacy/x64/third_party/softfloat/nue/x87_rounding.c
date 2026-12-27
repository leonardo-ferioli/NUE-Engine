// The operations of the x87 unit that round, over SoftFloat, as include/nue_legacy/x64/x64_x87.h declares and calls them. They are behind plain functions because SoftFloat's
// header gives its own types the names float32_t and float64_t, which on ARM belong to the compiler, and generated code includes that compiler's header.
//
// `control` is the x87 control word: rounding in bits 10 and 11, precision in bits 8 and 9. What each function answers is bits of the status word: the exceptions it met, and C1 when
// an inexact result is larger in magnitude than the exact one. A denormal with its leading bit set (a pseudo-denormal) has to come with exponent 1, and the patterns that the unit
// refuses do not come here: SoftFloat does not know them.
#include <stdbool.h>
#include <stdint.h>
#include "platform.h"
#include "internals.h"
#include "softfloat.h"

struct x64_f80 { uint64_t m; uint16_t se, from_denormal; };          // X64F80

enum { kInvalid = 0x01, kZeroDivide = 0x04, kOverflow = 0x08, kUnderflow = 0x10, kInexact = 0x20, kC1 = 0x200 };
enum { kNearest = 0, kDown = 1, kUp = 2 };                           // 3: toward zero

static unsigned rounding_of(uint16_t control) { return control >> 10 & 3; }

static void begin(uint16_t control) {
    static const uint8_t kModes[4] = {softfloat_round_near_even, softfloat_round_min, softfloat_round_max, softfloat_round_minMag};
    static const uint8_t kPrecisions[4] = {32, 80, 64, 80};           // of the format whose significand it is: 24, 64 (the reserved value), 53 and 64 bits
    softfloat_roundingMode = kModes[rounding_of(control)];
    extF80_roundingPrecision = kPrecisions[control >> 8 & 3];
    softfloat_exceptionFlags = 0;
}
static uint32_t happened(void) {
    const unsigned f = softfloat_exceptionFlags;
    return (f & softfloat_flag_invalid ? kInvalid : 0) | (f & softfloat_flag_infinite ? kZeroDivide : 0) | (f & softfloat_flag_overflow ? kOverflow : 0)
         | (f & softfloat_flag_underflow ? kUnderflow : 0) | (f & softfloat_flag_inexact ? kInexact : 0);
}
// Whether a directed rounding took an inexact result away from zero. To nearest, the caller asks for the truncated result too and compares.
static bool away(unsigned rounding, bool negative) { return rounding == kDown ? negative : rounding == kUp && !negative; }

static extFloat80_t in(const struct x64_f80* v) {
    extFloat80_t r;
    r.signif = v->m;
    r.signExp = v->se;
    return r;
}
static void out(struct x64_f80* r, extFloat80_t v) { r->m = v.signif; r->se = v.signExp; r->from_denormal = 0; }
static bool same(extFloat80_t a, extFloat80_t b) { return a.signif == b.signif && a.signExp == b.signExp; }

static extFloat80_t calculate(uint32_t operation, extFloat80_t a, extFloat80_t b) {      // the numbers are X64F80Operation's
    switch (operation) {
    case 0: return extF80_add(a, b);
    case 1: return extF80_sub(a, b);
    case 2: return extF80_mul(a, b);
    case 3: return extF80_div(a, b);
    case 4: return extF80_sqrt(a);
    default: return extF80_roundToInt(a, softfloat_roundingMode, true);
    }
}

uint32_t x64_f80_operation(uint32_t operation, const struct x64_f80* a, const struct x64_f80* b, uint16_t control, struct x64_f80* r) {
    const extFloat80_t x = in(a), y = in(b);
    begin(control);
    const extFloat80_t z = calculate(operation, x, y);
    uint32_t flags = happened();
    if (flags & kInexact) {
        bool up = away(rounding_of(control), z.signExp >> 15);
        if (rounding_of(control) == kNearest) { softfloat_roundingMode = softfloat_round_minMag; up = !same(z, calculate(operation, x, y)); }
        if (up) flags |= kC1;
    }
    out(r, z);
    return flags;
}

uint32_t x64_f80_round(uint32_t negative, int32_t exponent, uint64_t m, uint16_t control, struct x64_f80* r) {
    begin(control);
    const extFloat80_t z = softfloat_roundPackToExtF80(negative != 0, exponent, m, 0, 80);
    uint32_t flags = happened();
    if (flags & kInexact) {
        bool up = away(rounding_of(control), negative != 0);
        if (rounding_of(control) == kNearest) { softfloat_roundingMode = softfloat_round_minMag; up = !same(z, softfloat_roundPackToExtF80(negative != 0, exponent, m, 0, 80)); }
        if (up) flags |= kC1;
    }
    out(r, z);
    return flags;
}

uint32_t x64_f80_to_f32(const struct x64_f80* a, uint16_t control, uint32_t* r) {
    begin(control);
    *r = extF80_to_f32(in(a)).v;
    uint32_t flags = happened();
    if (flags & kInexact) {
        bool up = away(rounding_of(control), a->se >> 15);
        if (rounding_of(control) == kNearest) { softfloat_roundingMode = softfloat_round_minMag; up = *r != extF80_to_f32(in(a)).v; }
        if (up) flags |= kC1;
    }
    return flags;
}

uint32_t x64_f80_to_f64(const struct x64_f80* a, uint16_t control, uint64_t* r) {
    begin(control);
    *r = extF80_to_f64(in(a)).v;
    uint32_t flags = happened();
    if (flags & kInexact) {
        bool up = away(rounding_of(control), a->se >> 15);
        if (rounding_of(control) == kNearest) { softfloat_roundingMode = softfloat_round_minMag; up = *r != extF80_to_f64(in(a)).v; }
        if (up) flags |= kC1;
    }
    return flags;
}

uint32_t x64_f80_to_i64(const struct x64_f80* a, uint16_t control, int64_t* r) {
    begin(control);
    *r = extF80_to_i64(in(a), softfloat_roundingMode, true);         // the smallest integer, with the invalid flag, when it does not fit
    uint32_t flags = happened();
    if (flags & kInexact) {
        bool up = away(rounding_of(control), a->se >> 15);
        if (rounding_of(control) == kNearest) up = *r != extF80_to_i64(in(a), softfloat_round_minMag, false);
        if (up) flags |= kC1;
    }
    return flags;
}
