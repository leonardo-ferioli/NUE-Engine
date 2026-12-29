// How functions are called: more arguments than registers, structures in registers, in memory and as results, any number of arguments, calls that do not come back here, and
// calls that go through the table of the linker.
#include "subject.hpp"
#include <stdarg.h>

namespace {

// ---- calls at the end of a function take its place: two million of them need the stack of one
struct Walk { uint64_t sum; uint32_t left; };
uint64_t odd(Walk* w, uint32_t v);
NOINLINE uint64_t even(Walk* w, uint32_t v) {
    if (!w->left--) return w->sum;
    w->sum += v;
    [[clang::musttail]] return odd(w, v * 5 + 1);
}
NOINLINE uint64_t odd(Walk* w, uint32_t v) {
    if (!w->left--) return ~w->sum;
    w->sum ^= uint64_t(v) << 13;
    [[clang::musttail]] return even(w, v + 3);
}
using Step = uint64_t (*)(Walk*, uint32_t);
extern const Step kSteps[4];
template <uint32_t kStep> NOINLINE uint64_t step(Walk* w, uint32_t v) {                 // through a pointer: how an interpreter goes from one order to the next
    if (!w->left--) return w->sum + kStep;
    w->sum = w->sum * 31 + (v ^ kStep);
    [[clang::musttail]] return kSteps[(v >> 7) & 3](w, v * 1103515245 + 12345);
}
const Step kSteps[4] = {&step<0>, &step<1>, &step<2>, &step<3>};

// ---- arguments
NOINLINE uint64_t many(uint8_t a, int16_t b, uint32_t c, int64_t d, uint8_t e, uint8_t f, uint8_t g, uint8_t h, int8_t i, uint16_t j, int32_t k, uint64_t l, bool m) {
    return a + uint64_t(int64_t(b)) * 3 + c * 5ull + uint64_t(d) * 7 + e * 11u + f * 13u + g * 17u + h * 19u + uint64_t(int64_t(i)) * 23 + j * 29u + uint64_t(int64_t(k)) * 31 + l * 37 + m * 41u;
}
NOINLINE double mixed(float a, int32_t b, double c, uint64_t d, float e, float f, double g, float h, double i, float j, float k, int32_t l, double m) {
    return a + b * 2 + c * 3 + double(d) * 4 + e * 5 + f * 6 + g * 7 + h * 8 + i * 9 + j * 10 + k * 11 + l * 12 + m * 13;
}
struct Small { uint32_t a; uint8_t b; uint16_t c; };                                    // 8 bytes: one register
struct Pair { uint64_t a; int32_t b; };                                                 // 16: two
struct Large { uint32_t v[9]; };                                                        // a copy in memory, and the result where x8 says
struct Three { float x, y, z; };                                                        // three registers of floating point
struct Four { double a, b, c, d; };
struct Mixed { float a; uint32_t b; };                                                  // not all of one kind: a general register
NOINLINE Small next(Small s) { return {s.a + 1, uint8_t(s.b * 3), uint16_t(s.c - s.a)}; }
NOINLINE Pair next(Pair p, Small s) { return {p.a * 3 + s.a, p.b - s.c}; }
NOINLINE Large next(Large l, uint32_t by) { Large r; for (uint32_t n = 0; n < 9; ++n) r.v[n] = l.v[(n + by) % 9] * 3 + n; l.v[0] = 0; return r; }
NOINLINE Three cross(Three a, Three b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
NOINLINE Four next(Four f, Three t) { return {f.d + double(t.x), f.a - double(t.y), f.b * double(t.z), f.c * 0.5}; }
NOINLINE Mixed next(Mixed m) { return {m.a * 2 + float(m.b), m.b ^ 0xFFFF}; }
NOINLINE double behind(Four a, Four b, Four c, Three t) { return a.a + a.b * 2 + b.c * 3 + b.d * 4 + c.a * 5 + c.d * 6 + double(t.x + t.y * 7 + t.z * 8); }     // the third one is in memory
NOINLINE uint32_t behind(uint64_t a, uint64_t b, uint64_t c, uint64_t d, uint64_t e, uint64_t f, uint64_t g, Pair p, Large l) {
    return uint32_t(a + b * 2 + c * 3 + d * 4 + e * 5 + f * 6 + g * 7 + p.a * 8) + uint32_t(p.b) * 9 + l.v[3] * 10;
}

// ---- any number of arguments: the function saves all registers that may have one and reads them back
struct Numbers { uint64_t whole; double real; };
NOINLINE Numbers all(const char* kinds, ...) {
    Numbers r = {0, 0};
    va_list more, again;
    va_start(more, kinds);
    va_copy(again, more);
    for (const char* k = kinds; *k; ++k) {
        if (*k == 'i') r.whole = r.whole * 31 + uint64_t(int64_t(va_arg(more, int32_t)));
        if (*k == 'l') r.whole = r.whole * 31 + va_arg(more, uint64_t);
        if (*k == 'd') r.real = r.real * 0.5 + va_arg(more, double);
        if (*k == 'p') { const Pair p = va_arg(more, Pair); r.whole = r.whole * 31 + p.a + uint64_t(int64_t(p.b)); }
        if (*k == 't') { const Three t = va_arg(more, Three); r.real = r.real * 0.5 + double(t.x - t.y + t.z); }
        if (*k == 'L') { const Large l = va_arg(more, Large); r.whole = r.whole * 31 + l.v[8]; }
    }
    va_end(more);
    if (kinds[0] == 'i') r.whole ^= uint64_t(uint32_t(va_arg(again, int32_t))) << 32;
    va_end(again);
    return r;
}

// ---- space on the stack that is known only then
NOINLINE uint32_t with_room(uint32_t count, uint32_t deep) {
    uint32_t* const v = static_cast<uint32_t*>(__builtin_alloca_with_align(count * 4, 512));
    uint32_t r = uintptr_t(v) % 64 != 0;
    for (uint32_t n = 0; n < count; ++n) v[n] = n * deep;
    if (deep) r += with_room(count + deep, deep - 1);
    for (uint32_t n = 0; n < count; ++n) r = r * 3 + v[n];
    return r;
}
NOINLINE uint32_t deep(uint32_t n) { return n < 2 ? n : deep(n - 1) + deep(n - 2); }
NOINLINE uint32_t ackermann(uint32_t m, uint32_t n) { return !m ? n + 1 : !n ? ackermann(m - 1, 1) : ackermann(m - 1, ackermann(m, n - 1)); }

}  // namespace

// Others may put their own in its place, so calls of it go through the table, also from here.
extern "C" __attribute__((visibility("default"))) NOINLINE uint32_t subject_calls_visible(uint32_t v) { return v * 7 + 1; }
extern "C" __attribute__((visibility("default"))) uint32_t subject_calls_variable;
uint32_t subject_calls_variable = 5;

SUBJECT(calls) {
    Walk w = {0, hidden(2000000u)};
    const uint64_t a = even(&w, 1);
    w = {1, hidden(2000001u)};
    const uint64_t b = step<2>(&w, 77);
    say("%lx %lx\n", a, b);
    say("%lx ", many(200, -300, 4000000000u, -5000000000, 1, 2, 3, 4, -100, 60000, -70000, 1ull << 60, true));
    say("%f\n", mixed(1.5f, -2, 2.5, 1ull << 40, 3.5f, 4.5f, 5.5, 6.5f, 7.5, 8.5f, 9.5f, 100, 0.1));

    Small s = {5, 100, 3};
    Pair p = {1ull << 50, -7};
    Large l = {{1, 2, 3, 4, 5, 6, 7, 8, 9}};
    Three t = {1, 2.5f, -3}, u = {0.5f, -1, 4};
    Four f = {1, 2, 3, 4};
    Mixed m = {1.5f, 70000};
    for (uint32_t n = 0; n < 5; ++n) s = next(s), p = next(p, s), l = next(l, n), t = cross(t, u), f = next(f, t), m = next(m);
    say("%u %u %u, %lx %d, %x %x, %f %f %f\n", s.a, uint32_t(s.b), uint32_t(s.c), p.a, p.b, l.v[0], l.v[8], double(t.x), double(t.y), double(t.z));
    say("%f %f %f %f, %f %u, %f %u\n", f.a, f.b, f.c, f.d, double(m.a), m.b, behind(f, f, f, t), behind(1, 2, 3, 4, 5, 6, 7, p, l));
    Numbers r = all("ildpiiildddddddtdLip", -1, uint64_t(1) << 40, 1.5, p, 3, 4, 5, uint64_t(6), 2.5, 3.5, 4.5, 5.5, 6.5, 7.5, 8.5, t, 9.5, l, 10, p);
    say("%lx %f\n", r.whole, r.real);
    r = all("tttdp", t, u, t, 0.25, p);                                                 // the third structure has no room in what is left of the registers
    say("%lx %f\n", r.whole, r.real);
    say("%x %u %u\n", with_room(5, 6), deep(20), ackermann(2, 7));
    uint32_t v = subject_calls_variable;
    for (uint32_t n = 0; n < 5; ++n) v = subject_calls_visible(v);
    subject_calls_variable = v;
    uint32_t (*volatile const visible)(uint32_t) = &subject_calls_visible;
    say("%u %u\n", v, visible(subject_calls_variable));
}
