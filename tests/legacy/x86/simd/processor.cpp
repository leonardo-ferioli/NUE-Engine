// The helpers against the MMX and SSE unit of the processor that runs the test: the same bytes, with registers and with memory, in every direction of rounding and with
// flush-to-zero, bit for bit. Of two operands that are NaNs either one may come out (sse.h). The estimates only have to be as near as the manual says.
#include "instructions.hpp"
#include "values.hpp"

#if !X86_SSE_HOST
int main() {
    std::printf("no SSE unit here\n");
    return 77;
}
#else
#include <cmath>

using namespace simd_test;

namespace {

using OnProcessor = void (*)(X86Xmm* d, const X86Xmm* s);
// mm0, xmm0 = d; mm1, xmm1 = s; ecx = the lowest word of s, or rcx = its address; the instruction; the result over the lower end of d.
#define NATIVE(ecx, modrm, store, last, ...) \
    [](X86Xmm* d, const X86Xmm* s) { \
        __asm__ __volatile__("movq (%[d]), %%mm0\n movups (%[d]), %%xmm0\n movq (%[s]), %%mm1\n movups (%[s]), %%xmm1\n xorl %%eax, %%eax\n " ecx "\n" \
                             ".byte " #__VA_ARGS__ ", " modrm ", " #last "\n " store "\n emms\n" \
                             : : [d] "r"(d), [s] "r"(s) : "rax", "rcx", "mm0", "mm1", "xmm0", "xmm1", "cc", "memory"); \
    }
#define STORE_Mm "movq %%mm0, (%[d])"
#define STORE_Xmm "movups %%xmm0, (%[d])"
#define STORE_Eax "movl %%eax, (%[d])"
#define ROW(result, forms, name, expression, last, ...) \
    {#name, forms, SIMD_HELPER(expression), NATIVE("movl (%[s]), %%ecx", "0xC1", STORE_##result, last, __VA_ARGS__), NATIVE("movq %[s], %%rcx", "0x01", STORE_##result, last, __VA_ARGS__)},

struct Case {
    const char* name;
    Forms forms;
    X86Xmm (*helper)(const X86Xmm& d, const X86Xmm& s);
    OnProcessor with_register, with_memory;
};
const Case kMmx[] = {SIMD_MMX_INSTRUCTIONS(ROW)};
const Case kSse[] = {SIMD_SSE_INSTRUCTIONS(ROW)};
const Case kEstimates[] = {SIMD_ESTIMATES(ROW)};

template <class Check> void run(const Case& c, uint32_t mode, const Operands& o, Check check) {
    const size_t count = o.d.size();
    std::vector<X86Xmm> theirs(count), theirs_memory(count), ours(count);
    with_mode(mode, [&] {
        for (size_t n = 0; n < count; ++n) {
            theirs[n] = theirs_memory[n] = o.d[n];
            if (c.forms != Memory) c.with_register(&theirs[n], &o.s[n]);
            if (c.forms != Register) c.with_memory(&theirs_memory[n], &o.s[n]);
            ours[n] = c.helper(o.d[n], o.s[n]);
        }
    });
    for (size_t n = 0; n < count; ++n) {
        if (c.forms != Memory) check(o.d[n], o.s[n], ours[n], theirs[n]);
        if (c.forms != Register) check(o.d[n], o.s[n], ours[n], theirs_memory[n]);
    }
}

Operands integer_operands() {
    Operands o;
    const auto add = [&](uint64_t d, uint64_t s, uint64_t rest) { X86Xmm v; v.q[0] = d; v.q[1] = rest; o.d.push_back(v); v.q[0] = s; o.s.push_back(v); };
    for (const uint64_t d : integers()) for (const uint64_t s : integers()) add(d, s, d ^ s);
    Random random{9};
    for (int n = 0; n < 20000; ++n) add(any_integer(random), n & 1 ? any_integer(random) : random.below(70), random.next());
    return o;
}

TEST_CASE(mmx) {
    const Operands o = integer_operands();
    for (const Case& c : kMmx) {
        Compare compare(c.name);
        run(c, kNearest, o, [&](const X86Xmm& d, const X86Xmm& s, const X86Xmm& got, const X86Xmm& want) { compare(d, s, got, want); });
    }
    std::printf("  %d instructions\n", int(std::size(kMmx)));
}

TEST_CASE(sse) {
    const Operands numbers = float_operands(), integral = integer_operands();
    for (const Case& c : kSse) {
        Compare compare(c.name);
        for (const uint32_t mode : {kNearest, kDown, kUp, kToZero, kFlush}) {
            const auto check = [&](const X86Xmm& d, const X86Xmm& s, const X86Xmm& got, const X86Xmm& want) { compare(d, s, got, want, true); };
            run(c, mode, numbers, check);
            run(c, mode, integral, check);
        }
    }
    std::printf("  %d instructions\n", int(std::size(kSse)));
}

TEST_CASE(estimates) {
    const Operands& o = float_operands();
    for (const Case& c : kEstimates) {
        int wrong = 0;
        run(c, kNearest, o, [&](const X86Xmm& d, const X86Xmm& s, const X86Xmm& got, const X86Xmm& want) {
            for (int n = 0; n < 4; ++n) {
                if (got.u[n] == want.u[n]) continue;
                const double mine = got.f[n], theirs = want.f[n];
                bool good = std::isfinite(mine) && std::isfinite(theirs) && std::fabs(mine - theirs) <= 1.5 * 0x1p-12 * std::fabs(mine);
                good = good || (std::fabs(mine) < 0x1.01p-126 && std::fabs(theirs) < 0x1.01p-126);        // around 2^-126 processors do not agree which results are 0
                if (!good && ++wrong <= 5) std::printf("  %s %08x: %08x here, %08x on the processor\n", c.name, unsigned(s.u[n]), unsigned(got.u[n]), unsigned(want.u[n]));
                (void)d;
            }
        });
        CHECK_EQ(wrong, 0);
    }
}

// comiss and ucomiss over flags that are set. seto and lahf show all six.
template <int Opcode> uint32_t flags_of(const X86Xmm& d, const X86Xmm& s) {
    uint32_t r = 0;
    __asm__ __volatile__("movups (%[d]), %%xmm0\n movups (%[s]), %%xmm1\n xorl %%eax, %%eax\n movb $0x7F, %%cl\n addb $0x01, %%cl\n"
                         ".byte 0x0F, %c[opcode], 0xC1\n lahf\n seto %%al\n movl %%eax, %[r]\n"
                         : [r] "=m"(r) : [d] "r"(&d), [s] "r"(&s), [opcode] "i"(Opcode) : "rax", "rcx", "xmm0", "xmm1", "cc", "memory");
    return (r >> 8 & 0xD5) | (r & 1) << 11;                                                  // without the bit that always reads as 1
}
TEST_CASE(flags) {
    const Operands& o = float_operands();
    Compare ordered("comiss"), unordered("ucomiss");
    for (size_t n = 0; n < o.d.size(); ++n) {
        X86Flags f{1, 1, 1, 1, 1, 1};
        sse_comiss<X86_ARITHMETIC>(f, o.d[n].f[0], o.s[n].f[0]);
        const uint32_t ours = f.cf | f.pf << 2 | f.af << 4 | f.zf << 6 | f.sf << 7 | f.of << 11;
        ordered(o.d[n].u[0], o.s[n].u[0], ours, flags_of<0x2F>(o.d[n], o.s[n]));
        unordered(o.d[n].u[0], o.s[n].u[0], ours, flags_of<0x2E>(o.d[n], o.s[n]));
    }
}

// Which instructions put the x87 unit into MMX state, as emit_mmx.cpp and emit_sse_convert.cpp have it: with two values on its stack, one instruction, and a look at the environment.
#define STATE_AFTER(instruction) \
    [](const X86Xmm* memory, uint8_t* image) { \
        uint16_t mine = 0; \
        __asm__ __volatile__("fnstcw %[mine]\n fninit\n fld1\n fld1\n movups (%[memory]), %%xmm1\n" instruction "\n fnstenv (%[image])\n fninit\n fldcw %[mine]\n" \
                             : [mine] "+m"(mine) : [memory] "r"(memory), [image] "r"(image) : "rax", "mm0", "xmm0", "xmm1", "cc", "memory"); \
    }
TEST_CASE(state) {
    static const struct { const char* name; void (*run)(const X86Xmm* memory, uint8_t* image); bool media; } kRows[] = {
        {"movq mm0, m64", STATE_AFTER("movq (%[memory]), %%mm0"), true},
        {"movd eax, mm0", STATE_AFTER("movd %%mm0, %%eax"), true},
        {"pmovmskb eax, mm0", STATE_AFTER("pmovmskb %%mm0, %%eax"), true},
        {"cvtps2pi mm0, m64", STATE_AFTER("cvtps2pi (%[memory]), %%mm0"), true},
        {"cvtpi2ps xmm0, mm0", STATE_AFTER("cvtpi2ps %%mm0, %%xmm0"), true},
        {"cvtpi2ps xmm0, m64", STATE_AFTER("cvtpi2ps (%[memory]), %%xmm0"), false},
        {"addps xmm0, xmm1", STATE_AFTER("addps %%xmm1, %%xmm0"), false},
        {"cvtss2si eax, xmm1", STATE_AFTER("cvtss2si %%xmm1, %%eax"), false},
    };
    alignas(16) const X86Xmm memory = floats(1, 2, 3, 4);
    for (const auto& row : kRows) {
        uint8_t image[28] = {};
        row.run(&memory, image);
        const unsigned status = x86_ram_load<uint16_t>(image, 4), tags = x86_ram_load<uint16_t>(image, 8);
        unsigned empty = 0;
        for (int n = 0; n < 8; ++n) empty += (tags >> 2 * n & 3) == 3;
        const bool media = (status >> 11 & 7) == 0 && empty == 0;
        if (media != row.media) std::printf("  %s: status %04x, tags %04x\n", row.name, status, tags);
        CHECK_EQ(media, row.media);
    }
}

}  // namespace

TEST_MAIN_BEGIN
RUN(mmx);
RUN(sse);
RUN(estimates);
RUN(flags);
RUN(state);
TEST_MAIN_END
#endif
