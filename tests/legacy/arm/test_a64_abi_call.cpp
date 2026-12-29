// The procedure call standard, where the host calls the guest: a64_call with one function of the guest for each rule. The function looks where the standard says that its
// arguments are, and answers where a caller looks. Then everything through both ways at once.
#include "a64/landing/hand.hpp"

using namespace hand;

namespace {

struct Vec3 { float x, y, z; };
struct Quad { double m[4]; };
struct Planes { U128 p[2]; };
struct Three { uint32_t a, b, c; };
struct Sixteen { uint64_t a, b; };
struct Matrix { float m[16]; };
struct Seventeen { uint8_t b[17]; };
struct alignas(16) Around { uint64_t a, b; };                               // its members need 8 bytes, and the standard goes by them
struct Counted { int32_t n; Counted(int32_t v) : n(v) {} Counted(Counted&& o) noexcept : n(o.n) { o.n = 0; ++s_moves; } ~Counted() { ++s_gone; } static inline int s_moves, s_gone; };

}  // namespace
template <> inline constexpr uint32_t nue::legacy::arm::a64_alignment<Around> = 8;
namespace {

constexpr uint64_t kGuest = 0x7200000000;
A64Context g_seen;                                                          // the registers as the function found them
uint64_t g_stack[32];                                                       // and the stack above its sp
void look(A64Context& c) {
    g_seen = c;
    std::memcpy(g_stack, pointer<void>(c.x[31]), sizeof g_stack);
}
template <class T> T on_stack(uint64_t at) { T v; std::memcpy(&v, reinterpret_cast<const char*>(g_stack) + at, sizeof v); return v; }
float s(uint32_t n) { float v; std::memcpy(&v, &g_seen.v[n], 4); return v; }
double d(uint32_t n) { double v; std::memcpy(&v, &g_seen.v[n], 8); return v; }

struct Guest {
    A64Code code;
    Thread thread{code};
    A64Context& c = thread.c;
    uint64_t sp = c.x[31];
    Guest() {
        code.set(kGuest, &look);
        for (int n = 0; n < 31; ++n) c.x[n] = 0xBAD0 + n;
        for (int n = 0; n < 32; ++n) c.v[n] = ~U128(n);
        for (uint64_t at = 0; at < 256; at += 8) poke<uint64_t>(sp + at, 0x0FF11111 + at);
    }
    // sp and x30 are the caller's again, and nothing above its sp was written on.
    bool whole() const {
        for (uint64_t at = 0; at < 256; at += 8) if (peek<uint64_t>(sp + at) != 0x0FF11111 + at) return false;
        return c.x[31] == sp && c.x[30] == 0xBAD0 + 30 && c.x[29] == 0xBAD0 + 29;
    }
};

}  // namespace

TEST_CASE(registers_and_stack) {
    Guest g;
    a64_call(g.c, kGuest, -1, uint8_t(200), true, 'x', 5ull, 1.5f, nullptr, &g, 2.5, uint16_t(7), int64_t(-9), int8_t(-3));
    CHECK(int32_t(g_seen.x[0]) == -1 && (g_seen.x[1] & 0xFF) == 200 && (g_seen.x[2] & 0xFF) == 1 && (g_seen.x[3] & 0xFF) == 'x' && g_seen.x[4] == 5 && g_seen.x[5] == 0);
    CHECK(g_seen.x[6] == address(&g) && (g_seen.x[7] & 0xFFFF) == 7 && s(0) == 1.5f && d(1) == 2.5);
    CHECK(on_stack<int64_t>(0) == -9 && on_stack<int8_t>(8) == -3);
    CHECK(int64_t(g_seen.x[0]) == -1);                                      // a negative int is also right where the guest takes 64 bits
    CHECK_EQ(g_seen.x[31], g.sp - 16);
    CHECK_EQ(g_seen.x[30], kA64HostAddress);
    CHECK(g.whole());
    a64_call(g.c, kGuest);
    CHECK_EQ(g_seen.x[31], g.sp);                                           // nothing to pass, nothing taken
}
TEST_CASE(structures) {
    Guest g;
    a64_call(g.c, kGuest, Vec3{1, 2, 3}, Three{4, 5, 6}, Quad{{7, 8, 9, 10}}, Sixteen{11, 12}, 13.0f);
    CHECK(s(0) == 1 && s(1) == 2 && s(2) == 3 && d(3) == 7 && d(4) == 8 && d(5) == 9 && d(6) == 10 && s(7) == 13);
    CHECK(g_seen.x[0] == (uint64_t(5) << 32 | 4) && uint32_t(g_seen.x[1]) == 6 && g_seen.x[2] == 11 && g_seen.x[3] == 12);
    CHECK(g.whole());
    // On the stack: 32 bytes of doubles, vectors at a multiple of 16, a structure after seven whole numbers.
    a64_call(g.c, kGuest, Quad{{1, 2, 3, 4}}, 5.0f, Quad{{6, 7, 8, 9}}, 10.0f, Planes{{11, 12}}, 0, 0, 0, 0, 0, 0, 0, Sixteen{13, 14}, 15);
    CHECK(d(3) == 4 && s(4) == 5 && on_stack<Quad>(0).m[0] == 6 && on_stack<Quad>(0).m[3] == 9 && on_stack<float>(32) == 10);
    CHECK(on_stack<Planes>(48).p[0] == 11 && on_stack<Planes>(48).p[1] == 12 && on_stack<Sixteen>(80).a == 13 && on_stack<Sixteen>(80).b == 14 && on_stack<int32_t>(96) == 15);
    CHECK(g_seen.x[7] == 0xBAD0 + 7 && g_seen.x[31] == g.sp - 112);
    CHECK(g.whole());
    g.c.x[1] = 0xBAD0 + 1;
    a64_call(g.c, kGuest, 1, __int128(-2), Around{3, 4});                   // x1 is left out for the first structure and not for the second
    CHECK(g_seen.x[1] == 0xBAD0 + 1 && g_seen.x[2] == uint64_t(-2) && g_seen.x[3] == ~uint64_t(0) && g_seen.x[4] == 3 && g_seen.x[5] == 4);
    a64_call(g.c, kGuest, 1, 2, 3, 4, 5, 6, 7, 8, 9, __int128(-2), U128(6));
    CHECK(on_stack<int32_t>(0) == 9 && on_stack<__int128>(16) == -2 && g_seen.v[0] == 6);
}
// The caller makes the copy, and the function may write on it.
TEST_CASE(structures_by_address) {
    Guest g;
    static Matrix s_found;
    static Seventeen s_other;
    g.code.set(kGuest, [](A64Context& c) {
        look(c);
        s_found = peek<Matrix>(c.x[0]), s_other = peek<Seventeen>(peek<uint64_t>(c.x[31]));
        poke(c.x[0], -1.0f);
    });
    Matrix m{};
    m.m[0] = 1, m.m[15] = 16;
    Seventeen t{};
    t.b[16] = 17;
    a64_call(g.c, kGuest, m, 0, 0, 0, 0, 0, 0, 0, t, 5);
    CHECK(s_found.m[0] == 1 && s_found.m[15] == 16 && s_other.b[16] == 17 && m.m[0] == 1);
    CHECK(on_stack<int32_t>(8) == 5 && g_seen.x[0] % 16 == 0 && g_seen.x[0] >= g_seen.x[31] + 16 && g_seen.x[0] + 64 <= g.sp);
    CHECK(g.whole());
}

TEST_CASE(results) {
    Guest g;
    A64Context& c = g.c;
    const auto answers = [&](A64Function f) { g.code.set(kGuest, f); };
    answers([](A64Context& k) { k.x[0] = 0xFFFFFFFFFFFFFF80, k.x[1] = 9; k.v[0] = U128(5) << 64 | 0x4000000000000000; });
    CHECK_EQ(a64_call<int8_t>(c, kGuest), -128);
    CHECK_EQ(a64_call<uint8_t>(c, kGuest), 128);
    CHECK_EQ(a64_call<int32_t>(c, kGuest), -128);
    CHECK_EQ(a64_call<uint32_t>(c, kGuest), 0xFFFFFF80u);
    CHECK_EQ(a64_call<int64_t>(c, kGuest), -128);
    CHECK(a64_call<Sixteen>(c, kGuest).b == 9 && a64_call<__int128>(c, kGuest) == (__int128(9) << 64 | 0xFFFFFFFFFFFFFF80));
    CHECK(a64_call<double>(c, kGuest) == 2 && a64_call<float>(c, kGuest) == 0 && a64_call<U128>(c, kGuest) == (U128(5) << 64 | 0x4000000000000000));
    answers([](A64Context& k) { k.x[0] = 0xFFFFFFFFFFFFFF00; });
    CHECK(!a64_call<bool>(c, kGuest));                                      // eight bits of it count
    answers([](A64Context& k) { for (uint32_t n = 0; n < 4; ++n) { const float v = float(n + 1); std::memcpy(&k.v[n], &v, 4); } });
    const Vec3 v = a64_call<Vec3>(c, kGuest);
    CHECK(v.x == 1 && v.y == 2 && v.z == 3);
    static int32_t s_there = 5;
    answers([](A64Context& k) { k.x[0] = address(&s_there); });
    a64_call<int32_t&>(c, kGuest) = 6;
    CHECK(s_there == 6 && *a64_call<const int32_t*>(c, kGuest) == 6);
    // By x8, on the guest's stack above the arguments; x8 need not be there any more afterwards.
    answers([](A64Context& k) { look(k); Matrix m{}; m.m[0] = float(k.x[0]), m.m[15] = on_stack<float>(0); poke(k.x[8], m); k.x[8] = 0; });
    const Matrix m = a64_call<Matrix>(c, kGuest, 7, 0.f, 0.f, 0.f, 0.f, 0.f, 0.f, 0.f, 0.f, 8.5f);
    CHECK(m.m[0] == 7 && m.m[1] == 0 && m.m[15] == 8.5f && g_seen.x[8] >= g_seen.x[31] + 16 && g_seen.x[8] + 64 <= g.sp);
    answers([](A64Context& k) { ::new (pointer<void>(k.x[8])) Counted(31); });
    {
        const Counted n = a64_call<Counted>(c, kGuest);
        CHECK(n.n == 31 && Counted::s_moves == 1 && Counted::s_gone == 1);
    }
    CHECK_EQ(Counted::s_gone, 2);
    CHECK(g.whole());
}

// ---- classes of the guest: an object with two tables of virtual functions, the second one 16 bytes into it
TEST_CASE(member_pointers) {
    Guest g;
    struct Object { uint64_t table; uint64_t n; uint64_t second_table; uint64_t m; };
    const uint64_t kPlain = kGuest + 0x100, kFirst = kGuest + 0x200, kSecond = kGuest + 0x300;
    g.code.set(kPlain, [](A64Context& c) { c.x[0] = peek<uint64_t>(c.x[0] + 8) + c.x[1]; });
    g.code.set(kFirst, [](A64Context& c) { c.x[0] = peek<uint64_t>(c.x[0] + 8) * c.x[1]; });
    g.code.set(kSecond, [](A64Context& c) { double v; std::memcpy(&v, &c.v[0], 8); v += double(peek<uint64_t>(c.x[0] + 8)); c.v[0] = 0; std::memcpy(&c.v[0], &v, 8); });
    const uint64_t first[] = {0, kFirst}, second[] = {0, 0, kSecond};
    const Object o = {address(first), 40, address(second), 1000};
    CHECK_EQ(a64_call_member<uint64_t>(g.c, A64Member{kPlain, 0}, &o, 2), 42u);
    CHECK_EQ(a64_call_member<uint64_t>(g.c, A64Member{kPlain, 32}, &o, 2), 1002u);                  // of the base class 16 bytes further on: twice the way
    CHECK_EQ(a64_call_member<uint64_t>(g.c, A64Member{8, 1}, &o, 3), 120u);
    CHECK_EQ(a64_call_member<double>(g.c, A64Member{16, 33}, &o, 0.5), 1000.5);
    CHECK_EQ(a64_call_virtual<uint64_t>(g.c, &o, 1, 3), 120u);
    // As an argument it is a structure of 16 bytes.
    static A64Member s_member;
    g.code.set(kPlain, &a64_host<+[](int32_t, A64Member m) { s_member = m; }>);
    a64_call(g.c, kPlain, 1, A64Member{5, -32});
    CHECK(s_member.function == 5 && s_member.adjust == -32);
}

// ---- both ways: every value has to arrive, wherever it went. One host function takes three of each type between others that push them from register to register.
template <class T> struct Between {
    static inline bool s_good;
    static T there(int32_t a, T one, float b, double c, T two, uint8_t d, int64_t e, T three, float f, int32_t g) {
        s_good = a == -1 && b == 2.5f && c == 3.5 && d == 4 && e == -5 && f == 6.5f && g == -7 && !std::memcmp(&one, &two, sizeof(T));
        s_good &= std::memcmp(&one, &three, sizeof(T)) != 0;
        return three;
    }
    static void check(const T& one, const T& other) {
        Guest g;
        g.code.set(kGuest, &a64_host<&there>);
        const T back = a64_call<T>(g.c, kGuest, -1, one, 2.5f, 3.5, one, uint8_t(4), int64_t(-5), other, 6.5f, -7);
        CHECK(s_good);
        CHECK(!std::memcmp(&back, &other, sizeof(T)));
        CHECK(g.whole());
    }
};
TEST_CASE(there_and_back) {
    Between<int8_t>::check(-1, 1);
    Between<uint64_t>::check(~uint64_t(0), 3);
    Between<float>::check(-0.0f, 1.5f);
    Between<double>::check(1e300, -1.5);
    Between<U128>::check(U128(1) << 90, 7);
    Between<__int128>::check(-1, __int128(1) << 100);
    Between<Vec3>::check({1, 2, 3}, {4, 5, 6});
    Between<Quad>::check({{1, 2, 3, 4}}, {{5, 6, 7, 8}});
    Between<Planes>::check({{1, 2}}, {{3, 4}});
    Between<Three>::check({1, 2, 3}, {4, 5, 6});
    Between<Sixteen>::check({1, 2}, {3, 4});
    Between<Matrix>::check({{1, 2, 3}}, {{4, 5, 6}});
    Between<Seventeen>::check({{1, 2}}, {{3}});
    Between<Around>::check({1, 2}, {3, 4});
    Between<A64Member>::check({1, 2}, {3, 4});
}

TEST_MAIN_BEGIN
RUN(registers_and_stack);
RUN(structures);
RUN(structures_by_address);
RUN(results);
RUN(member_pointers);
RUN(there_and_back);
TEST_MAIN_END
