// `...` and va_list: a function that prints, called by a guest that is written by hand, and the lists that the guest's compiler makes (AAPCS64, appendix B).
#include "a64/landing/hand.hpp"

using namespace hand;

namespace {

struct Three { uint32_t a, b, c; };
struct Vec3 { float x, y, z; };
struct Planes { U128 p[2]; };
struct Matrix { float m[16]; };

// Takes what the letters name, and writes it down.
template <class Arguments> std::string written(const char* format, Arguments& more) {
    std::string text;
    char part[96];
    for (; *format; ++format) {
        const auto put = [&]<class... A>(const char* how, A... a) { std::snprintf(part, sizeof part, how, a...); text += part; };
        switch (*format) {
            case 'c': put("%d ", int(more.template next<int8_t>())); break;
            case 'i': put("%d ", more.template next<int32_t>()); break;
            case 'l': put("%lld ", static_cast<long long>(more.template next<int64_t>())); break;
            case 's': put("%s ", more.template next<const char*>()); break;
            case 'd': put("%g ", more.template next<double>()); break;
            case 'q': { const U128 v = more.template next<U128>(); put("%llx:%llx ", static_cast<unsigned long long>(v >> 64), static_cast<unsigned long long>(v)); break; }
            case 'w': { const __int128 v = more.template next<__int128>(); put("%lld:%lld ", static_cast<long long>(v >> 64), static_cast<long long>(v)); break; }
            case 't': { const Three v = more.template next<Three>(); put("(%u %u %u) ", v.a, v.b, v.c); break; }
            case 'v': { const Vec3 v = more.template next<Vec3>(); put("(%g %g %g) ", double(v.x), double(v.y), double(v.z)); break; }
            case 'p': { const Planes v = more.template next<Planes>(); put("(%llu %llu) ", static_cast<unsigned long long>(v.p[0]), static_cast<unsigned long long>(v.p[1])); break; }
            case 'm': { const Matrix v = more.template next<Matrix>(); put("[%g %g] ", double(v.m[0]), double(v.m[15])); break; }
        }
    }
    return text;
}
std::string g_text;
uint64_t g_callback;
int32_t print(const char* format, A64VarArgs more) { g_text = written(format, more); return int32_t(g_text.size()); }
int32_t print_at(double, void*, const char* format, A64VarArgs more) { g_text = written(format, more); return 0; }
int32_t print_by_hand(A64Context& c, const char* format) { A64VarArgs more(c, 1); g_text = written(format, more); return 0; }
// Calls the guest first, which leaves its own numbers in the registers.
int32_t print_later(A64Context& c, const char* format, A64VarArgs more) { a64_call(c, g_callback, 1, 2, 3, 4, 5, 6, 7, 8, 9.0, 10.0); g_text = written(format, more); return 0; }
int32_t print_list(const char* format, A64VaList* list) { A64VarArgs more(list); g_text = written(format, more); return 0; }

struct Machine {
    A64Code code;
    Thread thread{code};
    A64Context& c = thread.c;
    uint64_t sp = c.x[31];
    template <auto F> void run() { code.set(0x7300000000, &a64_host<F>); a64_go(c, 0x7300000000); }
    void d(uint32_t n, double v) { c.v[n] = ~U128(0); std::memcpy(&c.v[n], &v, 8); }
    void s(uint32_t n, float v) { c.v[n] = ~U128(0); std::memcpy(&c.v[n], &v, 4); }
};

}  // namespace

TEST_CASE(in_registers) {
    Machine m;
    m.c.x[0] = address("isdlc");
    m.c.x[1] = 0xFFFFFFFF00000000 | uint32_t(-5), m.c.x[2] = address("five"), m.d(0, 2.5), m.c.x[3] = uint64_t(INT64_MIN), m.c.x[4] = 0xFFFFFFFE;
    m.run<&print>();
    CHECK(is(g_text, "-5 five 2.5 -9223372036854775808 -2 "));
    CHECK_EQ(m.c.x[0], g_text.size());
    m.c.x[0] = address("isd"), m.run<&print_by_hand>();
    CHECK(is(g_text, "-5 five 2.5 "));
    // Behind the named ones of both kinds.
    m.d(0, 99), m.c.x[0] = 99, m.c.x[1] = address("id"), m.c.x[2] = 7, m.d(1, 0.125);
    m.run<&print_at>();
    CHECK(is(g_text, "7 0.125 "));
}
TEST_CASE(on_the_stack) {
    Machine m;                                                              // 7 whole numbers and 8 others in registers; from there on the stack has them in the order of the call
    m.c.x[0] = address("iiiiiiiddddddddidsqic");
    for (uint32_t n = 1; n < 8; ++n) m.c.x[n] = n;
    for (uint32_t n = 0; n < 8; ++n) m.d(n, n + 0.5);
    poke<uint64_t>(m.sp, 0xDEADDEAD00000008), poke(m.sp + 8, 8.5), poke(m.sp + 16, address("nine")), poke(m.sp + 32, U128(1) << 64 | 0xAB), poke(m.sp + 48, 10), poke(m.sp + 56, -11);
    m.run<&print>();
    CHECK(is(g_text, "1 2 3 4 5 6 7 0.5 1.5 2.5 3.5 4.5 5.5 6.5 7.5 8 8.5 nine 1:ab 10 -11 "));
}
TEST_CASE(structures) {
    Machine m;                                                              // passed as if they were named
    Matrix large{};
    large.m[0] = 4, large.m[15] = 5;
    m.c.x[0] = address("tvwmpttv");
    m.c.x[1] = uint64_t(2) << 32 | 1, m.c.x[2] = 3;
    m.s(0, 1), m.s(1, 2), m.s(2, 3);
    m.c.x[3] = 0xBAD, m.c.x[4] = 6, m.c.x[5] = uint64_t(-1);                // the pair begins at an even register
    m.c.x[6] = address(&large);
    m.c.v[3] = 7, m.c.v[4] = 8;
    m.c.x[7] = 0xBAD;                                                       // one register is not enough for 12 bytes
    poke(m.sp, Three{9, 10, 11}), poke(m.sp + 16, Three{12, 13, 14});
    m.s(5, 15), m.s(6, 16), m.s(7, 17);
    m.run<&print>();
    CHECK(is(g_text, "(1 2 3) (1 2 3) -1:6 [4 5] (7 8) (9 10 11) (12 13 14) (15 16 17) "));
}
TEST_CASE(registers_are_kept) {
    Machine m;
    g_callback = 0x7400000000;
    m.code.set(g_callback, [](A64Context& c) { for (uint32_t n = 0; n < 18; ++n) c.x[n] = 0xBAD, c.v[n] = 0xBAD; });
    m.c.x[0] = address("iid");
    m.c.x[1] = 1, m.c.x[2] = 2, m.d(0, 3.5);
    m.run<&print_later>();
    CHECK(is(g_text, "1 2 3.5 "));
}

// ---- va_list, as the first lines of a variadic function make it: the registers that no named argument took are stored below two addresses, and two numbers count up to 0
struct Saved {
    alignas(16) uint64_t general[8];
    U128 vector[8];
    alignas(16) uint8_t stack[256];
    A64VaList list;
    Saved(uint32_t named_general, uint32_t named_vector)
        : list{address(stack), address(general + 8), address(vector + 8), -8 * int32_t(8 - named_general), -16 * int32_t(8 - named_vector)} {
        std::memset(general, 0xA5, sizeof general), std::memset(vector, 0xA5, sizeof vector), std::memset(stack, 0xA5, sizeof stack);
    }
    void d(uint32_t n, double v) { std::memcpy(&vector[n], &v, 8); }
    void s(uint32_t n, float v) { std::memcpy(&vector[n], &v, 4); }
};
TEST_CASE(lists) {
    Machine m;
    Saved v(2, 1);                                                          // of a function with two pointers and a double before its `...`
    for (uint32_t n = 2; n < 8; ++n) v.general[n] = 0xFFFFFFFF00000000 | n;
    for (uint32_t n = 1; n < 8; ++n) v.d(n, n + 0.25);
    poke(address(v.stack), 8), poke(address(v.stack) + 8, 8.25), poke(address(v.stack) + 16, -1.0), poke(address(v.stack) + 32, U128(5)), poke(address(v.stack) + 48, address("end"));
    m.c.x[0] = address("iiiiiidddddddiddqs"), m.c.x[1] = address(&v.list);
    m.run<&print_list>();
    CHECK(is(g_text, "2 3 4 5 6 7 1.25 2.25 3.25 4.25 5.25 6.25 7.25 8 8.25 -1 0:5 end "));
    CHECK(v.list.stack == address(v.stack) + 56 && v.list.general == 0 && v.list.vector == 0);        // the guest can go on from there
    CHECK_EQ(A64VarArgs(address(&v.list)).next<uint32_t>(), 0xA5A5A5A5u);
    CHECK_EQ(v.list.stack, address(v.stack) + 64);
}
TEST_CASE(structures_in_lists) {
    Machine m;
    Matrix large{};
    large.m[0] = 4, large.m[15] = 5;
    Saved v(1, 0);
    v.general[1] = uint64_t(2) << 32 | 1, v.general[2] = 3;                 // three
    v.s(0, 1), v.s(1, 2), v.s(2, 3);                                        // Vec3: one register each, 16 bytes apart
    v.general[4] = 6, v.general[5] = uint64_t(-1);                          // the pair leaves general[3] out
    v.general[6] = address(&large);
    v.vector[3] = 7, v.vector[4] = 8;
    poke(address(v.stack), Three{9, 10, 11});                               // one register is left: the structure goes to the stack, and no whole number comes back from there
    poke(address(v.stack) + 16, 12);
    v.s(5, 15), v.s(6, 16), v.s(7, 17);
    poke(address(v.stack) + 24, Vec3{18, 19, 20});                          // no register is left; 12 bytes in 16
    poke(address(v.stack) + 48, Planes{{21, 22}});                          // at a multiple of 16
    poke(address(v.stack) + 80, address(&large));
    m.c.x[0] = address("tvwmptivvpm"), m.c.x[1] = address(&v.list);
    m.run<&print_list>();
    CHECK(is(g_text, "(1 2 3) (1 2 3) -1:6 [4 5] (7 8) (9 10 11) 12 (15 16 17) (18 19 20) (21 22) [4 5] "));
    CHECK_EQ(v.list.stack, address(v.stack) + 88);
    CHECK(v.list.general > 0);                                              // as the standard's own va_arg leaves it when something did not fit
}

TEST_MAIN_BEGIN
RUN(in_registers);
RUN(on_the_stack);
RUN(structures);
RUN(registers_are_kept);
RUN(lists);
RUN(structures_in_lists);
TEST_MAIN_END
