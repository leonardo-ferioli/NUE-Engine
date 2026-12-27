// The helpers against the x87 unit of the processor that runs the test: the same three registers, the same control word, one instruction, and then both are saved with
// fnsave. Compared: the tags and TOP, C0 to C3, the flags that the model keeps, and each full register, rounded to a double.
//
// Left out, because the model does not have them (x87.h): the flags for denormals, overflow, underflow and inexact results, C1 where it tells the direction of rounding,
// results beyond a double's exponents. The transcendentals may differ by one unit in the last place of a double: no processor today is a Pentium III.
#include "unit.hpp"

#if !defined(__x86_64__) && !defined(_M_X64)
int main() {
    std::printf("no x87 unit here\n");
    return 77;
}
#else
#include <cstdlib>
#include <iterator>

using namespace x87_test;

namespace {

using OnProcessor = void (*)(uint16_t control, const uint8_t* values, uint8_t* memory, uint8_t* image);
// st0 is the first of three values of ten bytes, 16 apart. rax is free, rcx points at 16 bytes of memory.
#define NATIVE(...) \
    [](uint16_t control, const uint8_t* values, uint8_t* memory, uint8_t* image) { \
        uint16_t mine = 0; \
        __asm__ __volatile__("fnstcw %[mine]\n fninit\n fldt 32(%[values])\n fldt 16(%[values])\n fldt (%[values])\n fldcw %[control]\n" __VA_ARGS__ \
                             "\n fnsave (%[image])\n fldcw %[mine]\n" \
                             : [mine] "+m"(mine) : [control] "m"(control), [values] "r"(values), [image] "r"(image), "c"(memory) : "rax", "cc", "memory"); \
    }
#define BYTES(...) ".byte " #__VA_ARGS__

struct Case {
    const char* name;
    OnProcessor native;
    void (*mine)(X86Context& c, uint8_t* memory);
    enum Kind : uint8_t { Exact, Near } kind = Exact;
    bool c1 = false;                                                                         // C1 means something else than rounding
};
template <class T> T load(const uint8_t* memory) { T v; std::memcpy(&v, memory, sizeof(T)); return v; }
template <class T> void store(uint8_t* memory, T v) { std::memcpy(memory, &v, sizeof(T)); }
void store_ten(uint8_t* memory, X87Tbyte v) { store(memory, v.lo); store(memory + 8, v.hi); }
double value_of(uint64_t lo, uint16_t hi) {
    static Unit u;
    u.clear();
    x87_fld_f80(u.ctx, lo, hi);
    return x87_get(u.ctx, 0);
}

int64_t order(double v) { const int64_t i = int64_t(bits(v)); return i < 0 ? INT64_MIN - i : i; }        // doubles as neighbours

struct Runner {
    Unit u;
    long long differ = 0, runs = 0;
    int reported = 0;

    void run(const Case& t, uint16_t control, double st0, double st1, double st2, const uint8_t* memory) {
        uint8_t values[48] = {}, theirs[108], ours[108], their_memory[16], our_memory[16];
        const double all[3] = {st0, st1, st2};
        X86Context& c = u.ctx;
        x87_fninit(c);
        for (int n = 2; n >= 0; --n) {
            x87_push(c, all[n]);
            store_ten(values + 16 * n, x87_fst_f80(c));
        }
        x87_fldcw(c, control);
        std::memcpy(their_memory, memory, 16);
        std::memcpy(our_memory, memory, 16);
        t.native(control, values, their_memory, theirs);
        t.mine(c, our_memory);
        x87_fnsave(c, ours, 108);

        // The tags say which registers there are; the class of each follows from its value.
        const uint16_t status = load<uint16_t>(theirs + 4), our_status = load<uint16_t>(ours + 4), tags = load<uint16_t>(theirs + 8), our_tags = load<uint16_t>(ours + 8);
        const unsigned look = X87_C0 | X87_C2 | X87_C3 | X87_IE | X87_ZE | X87_SF | 7 << 11 | (t.c1 || (status & X87_SF) ? unsigned(X87_C1) : 0u);
        bool same = ((status ^ our_status) & look) == 0, almost = false;
        for (int n = 0; n < 8; ++n) {
            const int physical = ((status >> 11) + n) & 7;
            const bool empty = (tags >> 2 * physical & 3) == 3;
            if (empty != ((our_tags >> 2 * physical & 3) == 3)) same = false;
            if (empty) continue;
            const uint64_t lo = load<uint64_t>(theirs + 28 + 10 * n);
            const uint16_t hi = load<uint16_t>(theirs + 36 + 10 * n);
            const int exponent = (hi & 0x7FFF) - 16383;
            if (lo && exponent != 16384 && (exponent > 1022 || exponent < -1021)) return;     // out of the model's range
            const double a = value_of(lo, hi), b = value_of(load<uint64_t>(ours + 28 + 10 * n), load<uint16_t>(ours + 36 + 10 * n));
            if (bits(a) == bits(b)) continue;
            if (t.kind == Case::Near && std::isfinite(a) && std::isfinite(b) && std::llabs(order(a) - order(b)) <= 1) almost = true;
            else same = false;
        }
        if (std::memcmp(their_memory, our_memory, 16)) same = false;
        ++runs;
        differ += almost;
        ++nue_test::checks();
        if (same) return;
        ++nue_test::failures();
        if (++reported > 40) return;
        std::printf("  %s, control %04x: %.17g, %.17g, %.17g\n    processor", t.name, control, st0, st1, st2);
        report(theirs, their_memory);
        std::printf("    helper   ");
        report(ours, our_memory);
    }
    static void report(const uint8_t* image, const uint8_t* memory) {
        const unsigned status = load<uint16_t>(image + 4);
        std::printf(" status %04x tags %04x", status, load<uint16_t>(image + 8));
        for (int n = 0; n < 4; ++n) std::printf(" %.17g", value_of(load<uint64_t>(image + 28 + 10 * n), load<uint16_t>(image + 36 + 10 * n)));
        std::printf(" memory");
        for (int n = 0; n < 10; ++n) std::printf(" %02x", memory[n]);
        std::printf("\n");
    }
};

// Opcodes as bytes: the assembler has its own opinion about which of fsub and fsubr is which.
const Case kArithmetic[] = {
    {"fadd st0, st1", NATIVE(BYTES(0xD8, 0xC1)), [](X86Context& c, uint8_t*) { x87_op<X87_ADD>(c, 0, 1); }},
    {"fmul st0, st1", NATIVE(BYTES(0xD8, 0xC9)), [](X86Context& c, uint8_t*) { x87_op<X87_MUL>(c, 0, 1); }},
    {"fsub st0, st1", NATIVE(BYTES(0xD8, 0xE1)), [](X86Context& c, uint8_t*) { x87_op<X87_SUB>(c, 0, 1); }},
    {"fsubr st0, st1", NATIVE(BYTES(0xD8, 0xE9)), [](X86Context& c, uint8_t*) { x87_op<X87_SUBR>(c, 0, 1); }},
    {"fdiv st0, st1", NATIVE(BYTES(0xD8, 0xF1)), [](X86Context& c, uint8_t*) { x87_op<X87_DIV>(c, 0, 1); }},
    {"fdivr st0, st1", NATIVE(BYTES(0xD8, 0xF9)), [](X86Context& c, uint8_t*) { x87_op<X87_DIVR>(c, 0, 1); }},
    {"DC E1: fsubr st1, st0", NATIVE(BYTES(0xDC, 0xE1)), [](X86Context& c, uint8_t*) { x87_op<X87_SUBR>(c, 1, 0); }},
    {"DC E9: fsub st1, st0", NATIVE(BYTES(0xDC, 0xE9)), [](X86Context& c, uint8_t*) { x87_op<X87_SUB>(c, 1, 0); }},
    {"DE F1: fdivrp st1, st0", NATIVE(BYTES(0xDE, 0xF1)), [](X86Context& c, uint8_t*) { x87_op<X87_DIVR>(c, 1, 0); x87_pop(c); }},
    {"DE F9: fdivp st1, st0", NATIVE(BYTES(0xDE, 0xF9)), [](X86Context& c, uint8_t*) { x87_op<X87_DIV>(c, 1, 0); x87_pop(c); }},
    {"fsqrt", NATIVE(BYTES(0xD9, 0xFA)), [](X86Context& c, uint8_t*) { x87_fsqrt(c); }},
    {"frndint", NATIVE(BYTES(0xD9, 0xFC)), [](X86Context& c, uint8_t*) { x87_frndint(c); }},
    {"fst m32", NATIVE(BYTES(0xD9, 0x11)), [](X86Context& c, uint8_t* m) { store(m, x87_fst_f32(c)); }},
    {"fistp m32", NATIVE(BYTES(0xDB, 0x19)), [](X86Context& c, uint8_t* m) { store(m, x87_fist<int32_t>(c)); x87_pop(c); }},
    {"fistp m16", NATIVE(BYTES(0xDF, 0x19)), [](X86Context& c, uint8_t* m) { store(m, x87_fist<int16_t>(c)); x87_pop(c); }},
    {"fistp m64", NATIVE(BYTES(0xDF, 0x39)), [](X86Context& c, uint8_t* m) { store(m, x87_fist<int64_t>(c)); x87_pop(c); }},
    {"fbstp", NATIVE(BYTES(0xDF, 0x31)), [](X86Context& c, uint8_t* m) { store_ten(m, x87_fbst(c)); x87_pop(c); }},
    {"fadd m32", NATIVE(BYTES(0xD8, 0x01)), [](X86Context& c, uint8_t* m) { x87_op_value<X87_ADD>(c, x87_f32(load<float>(m))); }},
    {"fsubr m64", NATIVE(BYTES(0xDC, 0x29)), [](X86Context& c, uint8_t* m) { x87_op_value<X87_SUBR>(c, load<double>(m)); }},
    {"fidiv m16", NATIVE(BYTES(0xDE, 0x31)), [](X86Context& c, uint8_t* m) { x87_op_value<X87_DIV>(c, double(load<int16_t>(m))); }},
    {"fimul m32", NATIVE(BYTES(0xDA, 0x09)), [](X86Context& c, uint8_t* m) { x87_op_value<X87_MUL>(c, double(load<int32_t>(m))); }},
};
// Independent of precision and direction, or nearly so.
const Case kOthers[] = {
    {"fchs", NATIVE(BYTES(0xD9, 0xE0)), [](X86Context& c, uint8_t*) { x87_fchs(c); }},
    {"fabs", NATIVE(BYTES(0xD9, 0xE1)), [](X86Context& c, uint8_t*) { x87_fabs(c); }},
    {"fscale", NATIVE(BYTES(0xD9, 0xFD)), [](X86Context& c, uint8_t*) { x87_fscale(c); }},
    {"fxtract", NATIVE(BYTES(0xD9, 0xF4)), [](X86Context& c, uint8_t*) { x87_fxtract(c); }},
    {"fprem", NATIVE(BYTES(0xD9, 0xF8)), [](X86Context& c, uint8_t*) { x87_fprem(c); }, Case::Exact, true},
    {"fprem1", NATIVE(BYTES(0xD9, 0xF5)), [](X86Context& c, uint8_t*) { x87_fprem1(c); }, Case::Exact, true},
    {"fcom st1", NATIVE(BYTES(0xD8, 0xD1)), [](X86Context& c, uint8_t*) { x87_fcom_st(c, 1); }, Case::Exact, true},
    {"fcompp", NATIVE(BYTES(0xDE, 0xD9)), [](X86Context& c, uint8_t*) { x87_fcom_st(c, 1); x87_pop(c); x87_pop(c); }, Case::Exact, true},
    {"fucomp st1", NATIVE(BYTES(0xDD, 0xE9)), [](X86Context& c, uint8_t*) { x87_fucom_st(c, 1); x87_pop(c); }, Case::Exact, true},
    {"fcom m64", NATIVE(BYTES(0xDC, 0x11)), [](X86Context& c, uint8_t* m) { x87_fcom(c, load<double>(m)); }, Case::Exact, true},
    {"ftst", NATIVE(BYTES(0xD9, 0xE4)), [](X86Context& c, uint8_t*) { x87_fcom(c, 0.0); }, Case::Exact, true},
    {"fxam", NATIVE(BYTES(0xD9, 0xE5)), [](X86Context& c, uint8_t*) { x87_fxam(c); }, Case::Exact, true},
    {"fcomi and lahf", NATIVE("orl $-1, %%eax\n negl %%eax\n" BYTES(0xDB, 0xF1) "\n lahf\n movb %%ah, (%%rcx)"),
     [](X86Context& c, uint8_t* m) { X86Flags f; x87_fcomi<X86_ARITHMETIC, false>(c, f, 1); *m = uint8_t(f.cf | 2 | f.pf << 2 | f.af << 4 | f.zf << 6 | f.sf << 7); }, Case::Exact, true},
    {"fucomip and lahf", NATIVE(BYTES(0xDF, 0xE9) "\n lahf\n movb %%ah, (%%rcx)"),
     [](X86Context& c, uint8_t* m) { X86Flags f; x87_fcomi<X86_ARITHMETIC, true>(c, f, 1); x87_pop(c); *m = uint8_t(f.cf | 2 | f.pf << 2 | f.af << 4 | f.zf << 6 | f.sf << 7); }, Case::Exact, true},
    {"fxch st2", NATIVE(BYTES(0xD9, 0xCA)), [](X86Context& c, uint8_t*) { x87_fxch(c, 2); }},
    {"fxch st4", NATIVE(BYTES(0xD9, 0xCC)), [](X86Context& c, uint8_t*) { x87_fxch(c, 4); }},
    {"fld st1", NATIVE(BYTES(0xD9, 0xC1)), [](X86Context& c, uint8_t*) { x87_fld_st(c, 1); }},
    {"fld st3", NATIVE(BYTES(0xD9, 0xC3)), [](X86Context& c, uint8_t*) { x87_fld_st(c, 3); }},
    {"fst st2", NATIVE(BYTES(0xDD, 0xD2)), [](X86Context& c, uint8_t*) { x87_fst_st(c, 2); }},
    {"fstp st4", NATIVE(BYTES(0xDD, 0xDC)), [](X86Context& c, uint8_t*) { x87_fst_st(c, 4); x87_pop(c); }},
    {"fadd st0, st5", NATIVE(BYTES(0xD8, 0xC5)), [](X86Context& c, uint8_t*) { x87_op<X87_ADD>(c, 0, 5); }},
    {"ffree st1", NATIVE(BYTES(0xDD, 0xC1)), [](X86Context& c, uint8_t*) { x87_ffree(c, 1); }},
    {"fincstp", NATIVE(BYTES(0xD9, 0xF7)), [](X86Context& c, uint8_t*) { x87_fincstp(c); }},
    {"fdecstp", NATIVE(BYTES(0xD9, 0xF6)), [](X86Context& c, uint8_t*) { x87_fdecstp(c); }},
    {"fdecstp, fst m64", NATIVE(BYTES(0xD9, 0xF6) "\n" BYTES(0xDD, 0x11)), [](X86Context& c, uint8_t* m) { x87_fdecstp(c); store(m, x87_fst_f64(c)); }},
    {"fxam of an empty one", NATIVE("fldz\n fchs\n" BYTES(0xDD, 0xD8) "\n" BYTES(0xD9, 0xF6) "\n" BYTES(0xD9, 0xE5)),
     [](X86Context& c, uint8_t*) { x87_push(c, 0); x87_fchs(c); x87_pop(c); x87_fdecstp(c); x87_fxam(c); }, Case::Exact, true},
    {"six loads", NATIVE("fld1\n fld1\n fld1\n fld1\n fld1\n fldz"), [](X86Context& c, uint8_t*) { for (int n = 0; n < 5; ++n) x87_push(c, 1); x87_push(c, 0); }},
    {"fcmovnb st0, st1", NATIVE("xorl %%eax, %%eax\n" BYTES(0xDB, 0xC1)), [](X86Context& c, uint8_t*) { x87_fcmov(c, 1, true); }},
    {"fcmovb st0, st1", NATIVE("xorl %%eax, %%eax\n" BYTES(0xDA, 0xC1)), [](X86Context& c, uint8_t*) { x87_fcmov(c, 1, false); }},
    {"fld m32", NATIVE(BYTES(0xD9, 0x01)), [](X86Context& c, uint8_t* m) { x87_fld(c, x87_f32(load<float>(m))); }},
    {"fld m64", NATIVE(BYTES(0xDD, 0x01)), [](X86Context& c, uint8_t* m) { x87_fld(c, load<double>(m)); }},
    {"fild m16", NATIVE(BYTES(0xDF, 0x01)), [](X86Context& c, uint8_t* m) { x87_push(c, double(load<int16_t>(m))); }},
    {"fild m32", NATIVE(BYTES(0xDB, 0x01)), [](X86Context& c, uint8_t* m) { x87_push(c, double(load<int32_t>(m))); }},
    {"fild m64, fistp m64", NATIVE(BYTES(0xDF, 0x29) "\n notq (%%rcx)\n" BYTES(0xDF, 0x39)), [](X86Context& c, uint8_t* m) { x87_fild64(c, load<int64_t>(m)); store(m, x87_fist<int64_t>(c)); x87_pop(c); }},
    {"fild m64, fchs, fstp m80", NATIVE(BYTES(0xDF, 0x29) "\n fchs\n" BYTES(0xDB, 0x39)), [](X86Context& c, uint8_t* m) { x87_fild64(c, load<int64_t>(m)); x87_fchs(c); store_ten(m, x87_fst_f80(c)); x87_pop(c); }},
    {"fild m64, fbstp", NATIVE(BYTES(0xDF, 0x29) "\n" BYTES(0xDF, 0x31)), [](X86Context& c, uint8_t* m) { x87_fild64(c, load<int64_t>(m)); store_ten(m, x87_fbst(c)); x87_pop(c); }},
    {"fstp m80", NATIVE(BYTES(0xDB, 0x39)), [](X86Context& c, uint8_t* m) { store_ten(m, x87_fst_f80(c)); x87_pop(c); }},
    {"fst m64", NATIVE(BYTES(0xDD, 0x11)), [](X86Context& c, uint8_t* m) { store(m, x87_fst_f64(c)); }},
    {"fldpi", NATIVE(BYTES(0xD9, 0xEB)), [](X86Context& c, uint8_t*) { x87_push(c, kX87Pi); }},
    {"fldl2t", NATIVE(BYTES(0xD9, 0xE9)), [](X86Context& c, uint8_t*) { x87_push(c, kX87L2T); }},
    {"fldl2e", NATIVE(BYTES(0xD9, 0xEA)), [](X86Context& c, uint8_t*) { x87_push(c, kX87L2E); }},
    {"fldlg2", NATIVE(BYTES(0xD9, 0xEC)), [](X86Context& c, uint8_t*) { x87_push(c, kX87Lg2); }},
    {"fldln2", NATIVE(BYTES(0xD9, 0xED)), [](X86Context& c, uint8_t*) { x87_push(c, kX87Ln2); }},
};
const Case kFunctions[] = {
    {"fsin", NATIVE(BYTES(0xD9, 0xFE)), [](X86Context& c, uint8_t*) { x87_fsin(c); }, Case::Near},
    {"fcos", NATIVE(BYTES(0xD9, 0xFF)), [](X86Context& c, uint8_t*) { x87_fcos(c); }, Case::Near},
    {"fsincos", NATIVE(BYTES(0xD9, 0xFB)), [](X86Context& c, uint8_t*) { x87_fsincos(c); }, Case::Near},
    {"fptan", NATIVE(BYTES(0xD9, 0xF2)), [](X86Context& c, uint8_t*) { x87_fptan(c); }, Case::Near},
    {"fpatan", NATIVE(BYTES(0xD9, 0xF3)), [](X86Context& c, uint8_t*) { x87_fpatan(c); }, Case::Near},
    {"fyl2x", NATIVE(BYTES(0xD9, 0xF1)), [](X86Context& c, uint8_t*) { x87_fyl2x(c); }, Case::Near},
};
const Case kSmall[] = {                                                                      // defined for small arguments only
    {"fyl2xp1", NATIVE(BYTES(0xD9, 0xF9)), [](X86Context& c, uint8_t*) { x87_fyl2xp1(c); }, Case::Near},
    {"f2xm1", NATIVE(BYTES(0xD9, 0xF0)), [](X86Context& c, uint8_t*) { x87_f2xm1(c); }, Case::Near},
};

const double kValues[] = {0.0, -0.0, 1, -1, 2, 0.5, -0.5, 1.5, 2.5, -2.5, 3, 7, 1e-10, 0.1, -0.7853981633974483, 3.141592653589793, 1e10, 32767.5, -32768.5, 2147483647.5, 0x1p63, -0x1p63, 0x1p64, 1e18, -999999999999999999.0,
                          1e30, 1e-40, 0x1.000001p0, 0x1.000003p0, kInfinity, -kInfinity, real(0xFFF8000000000000ull), real(0x7FF8000000000005ull), real(0xFFF8000000000009ull)};

void pairs(Runner& r, const Case& t, uint16_t control) {
    const uint8_t memory[16] = {0, 0, 0xC0, 0x3F, 0x99, 0x99, 0xF9, 0x3F};                 // 1.5f, and a double near 1.6
    for (const double a : kValues) for (const double b : kValues) r.run(t, control, a, b, 42, memory);
}
double any(Random& random) {
    const double v = random.real(-40, 40);
    switch (random.below(4)) { case 0: return double(float(v)); case 1: return double(int64_t(v)); case 2: return kValues[random.below(uint32_t(std::size(kValues)))]; default: return v; }
}
void any_memory(Random& random, uint8_t* memory) {
    for (int n = 0; n < 16; n += 8) store(memory + n, random.next());
    if (random.below(2)) store(memory, random.real(-30, 30));
    else if (random.below(2)) store(memory, float(random.real(-30, 30)));
}

}  // namespace

TEST_CASE(arithmetic) {
    Runner r;
    Random random{11};
    for (const Case& t : kArithmetic) {
        for (const uint16_t precision : {0x007F, 0x027F}) {
            for (unsigned direction = 0; direction < 4; ++direction) {
                const uint16_t control = uint16_t(precision | direction << 10);
                pairs(r, t, control);
                for (int n = 0; n < 2000; ++n) {
                    uint8_t memory[16];
                    any_memory(random, memory);
                    r.run(t, control, any(random), any(random), 1, memory);
                }
            }
        }
    }
    std::printf("  %lld runs\n", r.runs);
    CHECK(r.runs > 21 * 8 * 3000);                                                           // of 3,156 for each instruction and mode: few results are out of range
}

TEST_CASE(others) {
    Runner r;
    Random random{12};
    for (const Case& t : kOthers) {
        for (const uint16_t control : {uint16_t(0x027F), uint16_t(0x007F)}) {
            pairs(r, t, control);
            for (int n = 0; n < 2000; ++n) {
                uint8_t memory[16];
                any_memory(random, memory);
                r.run(t, control, any(random), any(random), any(random), memory);
            }
        }
    }
    std::printf("  %lld runs\n", r.runs);
    CHECK(r.runs > (long long)(std::size(kOthers)) * 2 * 2800);
}

TEST_CASE(functions) {
    const uint8_t memory[16] = {};
    const auto report = [](const Case& t, const Runner& r) {
        std::printf("  %-8s %lld of %lld one unit away\n", t.name, r.differ, r.runs);
        CHECK(r.runs > 9000);
        CHECK(r.differ * 500 < r.runs);                                                      // the last of 64 bits is seldom the one that decides
    };
    for (const Case& t : kFunctions) {
        Runner r;
        Random random{13};
        pairs(r, t, 0x027F);
        for (int n = 0; n < 10000; ++n) r.run(t, 0x027F, random.real(-20, n & 1 ? 4 : 16), random.real(-10, 10), 1, memory);
        report(t, r);
    }
    for (const Case& t : kSmall) {
        Runner r;
        Random random{14};
        for (int n = 0; n < 10000; ++n) r.run(t, 0x027F, random.real(-40, -3), random.real(-10, 10), 1, memory);
        report(t, r);
    }
}

TEST_MAIN_BEGIN
RUN(arithmetic);
RUN(others);
RUN(functions);
TEST_MAIN_END
#endif
