// Matrices and quaternions in double, which this processor has only in the x87 unit, and in float, which its compiler gives to SSE. Without SSE a float expression stays in
// an x87 register with more bits than a float has, and how many times it is rounded is the compiler's choice: the host could not say what comes out, so that kind is
// left out there (NO_SSE).
#include "programs.h"

#define REAL double
#define KIND(name) double_##name
#define ROOT(v) __builtin_sqrt(v)
#define PUT(v) put_double(v)
#include "matrix_kind.h"

#ifndef NO_SSE
#define REAL float
#define KIND(name) float_##name
#define ROOT(v) __builtin_sqrtf(v)
#define PUT(v) put_float(v)
#include "matrix_kind.h"
#endif

// Products of floats in double, rounded once: the same in every unit.
static APART float dot(const float* a, const float* b, int n) {
    double v = 0;
    while (n--) v += (double)*a++ * (double)*b++;
    return (float)v;
}

void matrices(void) {
    double_all();
#ifndef NO_SSE
    float_all();
#endif
    static float a[37], b[37];
    Random r = {3};
    for (int n = 0; n < 37; ++n) { a[n] = (float)((i32)next_random(&r) >> 8); b[n] = (float)((i32)next_random(&r) >> 20) * 0.25f; }
    for (int n = 0; n <= 37; n += 5) { put_float(dot(a, b, n)); put_char('\n'); }
}
