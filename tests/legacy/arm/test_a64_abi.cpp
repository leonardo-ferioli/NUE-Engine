// The procedure call standard, where the guest calls the host: one host function for each rule. The guest is written by hand: it fills registers and stack as the standard
// says (AAPCS64, "parameter passing"), and rubbish into everything that a function may not look at.
#include "a64/landing/hand.hpp"

using namespace hand;

namespace {

struct Vec2 { float x, y; };
struct Vec3 { float x, y, z; };
struct Segment2 { Vec2 from, to; };                                         // four floats, two structures deep
struct Row { double m[3]; };
struct Quad { double a, b; double rest[2]; };
struct Planes { U128 p[2]; };
struct One { double only; };
struct Mixed { float x; int32_t n; };
struct Two { float x; double y; };
struct Three { uint32_t a, b, c; };                                         // 12 bytes
struct Sixteen { uint64_t a, b; };
struct Tiny { uint8_t a, b, c; };
struct Wide128 { __int128 v; };
struct Matrix { float m[16]; };
struct Seventeen { uint8_t b[17]; };
union Mask { uint32_t u; float f; };                                        // a whole number in front: general registers
class Color {                                                               // hides its members, as the vectors of many libraries do
public:
    Color(float r, float g, float b, float a) : v_{r, g, b, a} {}
    float sum() const { return v_[0] + 2 * v_[1] + 4 * v_[2] + 8 * v_[3]; }
private:
    float v_[4];
};
union Point { Vec2 v; float f[2]; };                                        // floats all through, but the compiler cannot say so
struct Handle { int32_t n; Handle(int32_t v) : n(v) {} Handle(const Handle& o) : n(o.n + 1000) {} ~Handle() { n = -1; } };      // has copies counted: only its address travels
enum class Mode : uint8_t { A = 1, B = 200 };
enum Sign : int8_t { kMinus = -1, kPlus = 1 };
enum class Yes : bool { No, Yes };

}  // namespace
template <> struct nue::legacy::arm::a64_floats<Color> { using type = float; static constexpr uint32_t count = 4; };
template <> struct nue::legacy::arm::a64_floats<Point> { using type = float; static constexpr uint32_t count = 2; };
namespace {

// ---- what the compiler is asked about a type
template <class T, class F, uint32_t n> constexpr bool floats = std::is_same_v<typename a64_floats<T>::type, F> && a64_floats<T>::count == n;
static_assert(floats<Vec2, float, 2> && floats<Vec3, float, 3> && floats<Segment2, float, 4> && floats<Row, double, 3> && floats<Quad, double, 4> && floats<Planes, U128, 2> && floats<One, double, 1>);
static_assert(floats<Mixed, void, 0> && floats<Two, void, 0> && floats<Three, void, 0> && floats<Matrix, void, 0> && floats<Sixteen, void, 0> && floats<int, void, 0> && floats<Mask, void, 0>);
static_assert(!a64_abi::Unclear<Mask> && !a64_abi::Unclear<Color> && !a64_abi::Unclear<Point> && !a64_abi::Unclear<Vec3>);
union Points { Vec2 v; int32_t n; };
class Hidden { public: Hidden(float x) : x_(x) {} float x() const { return x_; } private: float x_; };
static_assert(a64_abi::Unclear<Points> && a64_abi::Unclear<Hidden>);        // a host function with one of these does not compile

// ---- the guest: a call with everything else in the registers
struct Call {
    A64Code code;
    Thread thread{code};
    A64Context& c = thread.c;
    uint64_t sp;
    Call() {
        for (int n = 0; n < 31; ++n) c.x[n] = 0xBADBADBADBAD0000 + n;
        for (int n = 0; n < 32; ++n) c.v[n] = U128(0x7FF8BAD0BAD0BAD0) << 64 | (0x7FC0BAD17FC0BAD0 + n);
        sp = c.x[31];
        for (uint64_t at = 0; at < 512; at += 8) poke<uint64_t>(sp + at, 0xDEADDEADDEADDEAD);
    }
    void x(uint32_t n, uint64_t v) { c.x[n] = v; }
    void w(uint32_t n, uint32_t v) { c.x[n] = 0xFFFFFFFF00000000 | v; }      // the upper half of the register means nothing
    void byte(uint32_t n, uint8_t v) { c.x[n] = 0xA5A5A5A5A5A5A500 | v; }
    void half(uint32_t n, uint16_t v) { c.x[n] = 0xA5A5A5A5A5A50000 | v; }
    void s(uint32_t n, float v) { std::memcpy(&c.v[n], &v, 4); }             // over the rubbish of the other lanes
    void d(uint32_t n, double v) { std::memcpy(&c.v[n], &v, 8); }
    void q(uint32_t n, U128 v) { c.v[n] = v; }
    template <class T> void stack(uint64_t at, const T& v) { poke(sp + at, v); }
    float s(uint32_t n) const { float v; std::memcpy(&v, &c.v[n], 4); return v; }
    double d(uint32_t n) const { double v; std::memcpy(&v, &c.v[n], 8); return v; }
    bool alone(uint32_t n, uint32_t bytes) const { return (c.v[n] >> (8 * bytes)) == 0; }       // a write to s0 or d0 clears the rest of the register
    // blr: through the table, as recompiled code does it.
    template <auto F> void run() {
        constexpr uint64_t kPlace = 0x7100000000;
        code.set(kPlace, &a64_host<F>);
        a64_go(c, kPlace);
        CHECK_EQ(c.x[31], sp);
    }
};

}  // namespace

// ---- integers and what is like them
static bool g_good;
static void narrow(int8_t a, uint8_t b, int16_t c, uint16_t d, int32_t e, uint32_t f, bool g, Mode h) {
    g_good = a == -2 && b == 254 && c == -300 && d == 65000 && e == -70000 && f == 4000000000 && g && h == Mode::B;
}
static void narrow_too(bool no, Sign sign, Yes yes, Yes none, char16_t letter, const char* text, std::nullptr_t, int64_t whole) {
    g_good = !no && sign == kMinus && yes == Yes::Yes && none == Yes::No && letter == u'\u00F1' && !std::strcmp(text, "text") && whole == INT64_MIN + 5;
}
TEST_CASE(narrow_integers) {
    Call c;
    c.byte(0, 0xFE), c.byte(1, 0xFE), c.half(2, uint16_t(-300)), c.half(3, 65000), c.w(4, uint32_t(-70000)), c.w(5, 4000000000), c.byte(6, 1), c.byte(7, 200);
    c.run<&narrow>();
    CHECK(g_good);
    Call e;
    e.byte(0, 0), e.byte(1, 0xFF), e.byte(2, 1), e.byte(3, 0), e.half(4, 0xF1), e.x(5, address("text")), e.x(7, uint64_t(INT64_MIN) + 5);
    e.run<&narrow_too>();
    CHECK(g_good);
}
static int64_t ten(int64_t a, int64_t b, int64_t c, int64_t d, int64_t e, int64_t f, int64_t g, int64_t h, int8_t i, int32_t j) { return a + 2 * b + 3 * c + 4 * d + 5 * e + 6 * f + 7 * g + 8 * h + 100 * i + 10000 * j; }
TEST_CASE(ninth_integer) {
    Call c;
    for (uint32_t n = 0; n < 8; ++n) c.x(n, n);                             // 2 + 6 + 12 + ... + 56 = 168
    c.stack<uint64_t>(0, 0xFFFFFFFFFFFFFF03), c.stack<uint64_t>(8, 0xDEADDEADFFFFFFFE);     // each has a word of its own
    c.run<&ten>();
    CHECK_EQ(int64_t(c.c.x[0]), 168 + 300 - 20000);
}

// ---- floating-point numbers count their own registers
static double turns(int32_t a, float b, uint64_t c, double d, float e, int32_t f, U128 g) { return a + 2 * b + 3 * double(c) + 4 * d + 5 * e + 6 * f + (g == (U128(7) << 64 | 9) ? 1000 : 0); }
TEST_CASE(both_kinds) {
    Call c;
    c.w(0, uint32_t(-1)), c.s(0, 0.5f), c.x(1, 10), c.d(1, 0.25), c.s(2, 3.0f), c.w(2, 100), c.q(3, U128(7) << 64 | 9);
    c.run<&turns>();
    CHECK_EQ(c.d(0), -1 + 1 + 30 + 1 + 15 + 600 + 1000.0);
    CHECK(c.alone(0, 8));
}
static float ten_floats(float a, float b, float c, float d, float e, float f, float g, float h, float i, double j, float k) { return a + b + c + d + e + f + g + h + 10 * i + float(100 * j) + 1000 * k; }
static bool vectors(U128, U128, U128, U128, U128, U128, U128, U128, float i, U128 j, int32_t k, float l) { return i == 1.5f && j == (U128(3) << 64 | 4) && k == 5 && l == 2.5f; }
TEST_CASE(ninth_float) {
    Call c;
    for (uint32_t n = 0; n < 8; ++n) c.s(n, 1);
    c.stack(0, 2.0f), c.stack(8, 3.0), c.stack(16, 4.0f);
    c.run<&ten_floats>();
    CHECK_EQ(c.s(0), 8 + 20 + 300 + 4000.0f);
    CHECK(c.alone(0, 4));
    Call v;                                                                 // a vector on the stack lies at a multiple of 16
    v.stack(0, 1.5f), v.stack(16, U128(3) << 64 | 4), v.stack(32, 2.5f), v.w(0, 5);
    v.run<&vectors>();
    CHECK_EQ(v.c.x[0], 1u);
}

// ---- structures in general registers
static uint64_t small(Three a, Tiny b, Sixteen c, int32_t d, Mask e) { return a.a == 1 && a.b == 2 && a.c == 3 && b.a == 4 && b.b == 5 && b.c == 6 && c.a == 7 && c.b == 8 && d == 9 && e.u == 10; }
static uint64_t mixed(Mixed a, float b, Two c) { return a.x == 1.5f && a.n == -4 && b == 2.5f && c.x == 3.5f && c.y == 4.5; }
TEST_CASE(small_structures) {
    Call c;
    c.x(0, uint64_t(2) << 32 | 1), c.w(1, 3), c.x(2, 0xFFFFFFFFFF060504), c.x(3, 7), c.x(4, 8), c.w(5, 9), c.w(6, 10);
    c.run<&small>();
    CHECK_EQ(c.c.x[0], 1u);
    Call m;                                                                 // not all of its members are floats: none goes to a vector register
    m.c.x[0] = uint64_t(uint32_t(-4)) << 32 | 0x3FC00000;
    m.s(0, 2.5f), m.w(1, 0x40600000), m.x(2, 0x4012000000000000);
    m.run<&mixed>();
    CHECK_EQ(m.c.x[0], 1u);
}
// One that does not fit into the registers that are left goes to the stack whole, and what comes after it goes there too: x7 stays unused.
static bool split(uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, Sixteen a, int32_t b, Three c, float d) {
    return a.a == 1 && a.b == 2 && b == 3 && c.a == 4 && c.b == 5 && c.c == 6 && d == 7;
}
TEST_CASE(no_structure_is_split) {
    Call c;
    c.stack(0, Sixteen{1, 2}), c.stack(16, 3), c.stack(24, Three{4, 5, 6}), c.s(0, 7);
    c.run<&split>();
    CHECK_EQ(c.c.x[0], 1u);
}

// ---- 16-byte alignment: an even register, or a multiple of 16 on the stack
static bool even(int32_t a, __int128 b, int32_t c, Wide128 d, int32_t e) { return a == 1 && b == -5 && c == 2 && d.v == (__int128(6) << 64 | 7) && e == 3; }
static bool even_stack(int64_t, int64_t, int64_t, int64_t, int64_t, int64_t, int64_t, int64_t, int64_t i, __int128 j, int32_t k) { return i == 1 && j == -2 && k == 3; }
static bool odd_left(int64_t, int64_t, int64_t, int64_t, int64_t, int64_t, int64_t g, __int128 h, int64_t i) { return g == 6 && h == -9 && i == 4; }
TEST_CASE(sixteen_byte_alignment) {
    Call c;                                                                 // x1 and x5 are left out
    c.w(0, 1), c.x(2, uint64_t(-5)), c.x(3, ~uint64_t(0)), c.w(4, 2), c.x(6, 7), c.x(7, 6), c.stack(0, 3);
    c.run<&even>();
    CHECK_EQ(c.c.x[0], 1u);
    Call s;
    s.stack<int64_t>(0, 1), s.stack<__int128>(16, -2), s.stack(32, 3);
    s.run<&even_stack>();
    CHECK_EQ(s.c.x[0], 1u);
    Call o;                                                                 // x7 is odd, and one is not enough: all of it on the stack, and i behind it
    o.x(6, 6), o.stack<__int128>(0, -9), o.stack<int64_t>(16, 4);
    o.run<&odd_left>();
    CHECK_EQ(o.c.x[0], 1u);
}

// ---- one to four equal floating-point members: a register for each
static float blend(Vec3 a, float b, Segment2 c) { return a.x + 10 * a.y + 100 * a.z + 1000 * b + (c.from.x == 5 && c.from.y == 6 && c.to.x == 7 && c.to.y == 8 ? 0.5f : 0); }
static double rows(int32_t i, Row r, One o, Quad q) { return r.m[i] + 10 * o.only + 100 * (q.a + q.b + q.rest[0]) + 1000 * q.rest[1]; }
static bool planes(Planes a, Color b, Point p) { return a.p[0] == 1 && a.p[1] == U128(2) << 64 && b.sum() == 1 + 4 + 12 + 32 && p.v.x == 1 && p.v.y == 2; }
TEST_CASE(homogeneous) {
    Call c;
    for (uint32_t n = 0; n < 8; ++n) c.s(n, float(n + 1));
    c.run<&blend>();
    CHECK_EQ(c.s(0), 1 + 20 + 300 + 4000 + 0.5f);
    Call r;
    r.w(0, 2);
    for (uint32_t n = 0; n < 8; ++n) r.d(n, n + 1);
    r.run<&rows>();
    CHECK_EQ(r.d(0), 3 + 40 + 100 * (5 + 6 + 7) + 8000.0);
    Call p;
    p.q(0, 1), p.q(1, U128(2) << 64), p.s(2, 1), p.s(3, 2), p.s(4, 3), p.s(5, 4), p.s(6, 1), p.s(7, 2);
    p.run<&planes>();
    CHECK_EQ(p.c.x[0], 1u);
}
// Three floats where two registers are left: all on the stack, packed as in memory, and no later float goes back into the registers.
static float late(Vec3, Vec3, Vec3 a, float b, Row c, int32_t d) { return a.x + 10 * a.y + 100 * a.z + 1000 * b + float(c.m[0] + c.m[1] + c.m[2]) / 64 + 10000 * d; }
static bool late_vectors(U128, U128, U128, U128, U128, U128, float, Planes b, float c) { return b.p[0] == 5 && b.p[1] == 6 && c == 7; }
TEST_CASE(homogeneous_on_the_stack) {
    Call c;
    c.stack(0, Vec3{1, 2, 3}), c.stack(16, 4.0f), c.stack(24, Row{{16, 32, 16}}), c.w(0, 5);
    c.run<&late>();
    CHECK_EQ(c.s(0), 1 + 20 + 300 + 4000 + 1 + 50000.0f);
    Call v;
    v.stack(0, Planes{{5, 6}}), v.stack(32, 7.0f);
    v.run<&late_vectors>();
    CHECK_EQ(v.c.x[0], 1u);
}

// ---- by address
static float larger(Matrix a, const Matrix& b, Matrix& c, Seventeen d) {
    a.m[0] = -1;                                                            // its own copy
    c.m[0] = 9;
    return a.m[1] + b.m[2] + c.m[3] + d.b[16];
}
static int32_t classes(const Handle& a, Handle* b, Handle&& c) { b->n = 70; return a.n + c.n; }
TEST_CASE(structures_by_address) {
    Matrix a{}, b{}, m{};
    for (int n = 0; n < 16; ++n) a.m[n] = float(n), b.m[n] = float(10 * n), m.m[n] = float(100 * n);
    Seventeen s{};
    s.b[16] = 5;
    Call c;
    c.x(0, address(&a)), c.x(1, address(&b)), c.x(2, address(&m)), c.x(3, address(&s));
    c.run<&larger>();
    CHECK_EQ(c.s(0), 1 + 20 + 300 + 5.0f);
    CHECK(a.m[0] == 0 && m.m[0] == 9);
    Handle h(1), i(2), j(3);
    Call k;
    k.x(0, address(&h)), k.x(1, address(&i)), k.x(2, address(&j));
    k.run<&classes>();
    CHECK(int32_t(k.c.x[0]) == 4 && h.n == 1 && i.n == 70 && j.n == 3);
}

// ---- results
static int8_t r_byte() { return -3; }
static bool r_bool() { return true; }
static uint32_t r_word() { return 0xFFFFFFFE; }
static Mode r_enum() { return Mode::B; }
static float r_float() { return 1.5f; }
static double r_double() { return 2.5; }
static U128 r_vector() { return U128(1) << 100 | 3; }
static __int128 r_wide() { return -7; }
static Vec3 r_floats() { return {1, 2, 3}; }
static Quad r_doubles() { return {1, 2, {3, 4}}; }
static Color r_color() { return {4, 3, 2, 1}; }
static Three r_three() { return {1, 2, 3}; }
static Sixteen r_sixteen() { return {5, 6}; }
static Matrix r_matrix(int32_t first, uint64_t second) { Matrix m{}; m.m[0] = float(first); m.m[15] = float(second); return m; }
static Handle r_handle() { return Handle(12); }
static int32_t g_place = 4;
static int32_t& r_reference() { return g_place; }
static const char* r_pointer() { return nullptr; }
static void r_nothing() {}
TEST_CASE(results) {
    { Call c; c.run<&r_byte>(); CHECK_EQ(int32_t(c.c.x[0]), -3); }
    { Call c; c.run<&r_bool>(); CHECK_EQ(c.c.x[0] & 0xFF, 1u); }
    { Call c; c.run<&r_word>(); CHECK_EQ(uint32_t(c.c.x[0]), 0xFFFFFFFEu); }
    { Call c; c.run<&r_enum>(); CHECK_EQ(c.c.x[0] & 0xFF, 200u); }
    { Call c; c.run<&r_float>(); CHECK(c.s(0) == 1.5f && c.alone(0, 4)); }
    { Call c; c.run<&r_double>(); CHECK(c.d(0) == 2.5 && c.alone(0, 8)); }
    { Call c; c.run<&r_vector>(); CHECK(c.c.v[0] == (U128(1) << 100 | 3)); }
    { Call c; c.run<&r_wide>(); CHECK(c.c.x[0] == uint64_t(-7) && c.c.x[1] == ~uint64_t(0)); }
    { Call c; c.run<&r_floats>(); CHECK(c.s(0) == 1 && c.s(1) == 2 && c.s(2) == 3 && c.alone(0, 4) && c.alone(1, 4) && c.alone(2, 4) && !c.alone(3, 4)); }
    { Call c; c.run<&r_doubles>(); CHECK(c.d(0) == 1 && c.d(1) == 2 && c.d(2) == 3 && c.d(3) == 4 && c.alone(3, 8)); }
    { Call c; c.run<&r_color>(); CHECK(c.s(0) == 4 && c.s(1) == 3 && c.s(2) == 2 && c.s(3) == 1); }
    { Call c; c.run<&r_three>(); CHECK(c.c.x[0] == (uint64_t(2) << 32 | 1) && uint32_t(c.c.x[1]) == 3 && c.c.x[2] == 0xBADBADBADBAD0002); }
    { Call c; c.run<&r_sixteen>(); CHECK(c.c.x[0] == 5 && c.c.x[1] == 6); }
    { Call c; c.run<&r_reference>(); CHECK_EQ(c.c.x[0], address(&g_place)); }
    { Call c; c.run<&r_pointer>(); CHECK_EQ(c.c.x[0], 0u); }
    { Call c; c.run<&r_nothing>(); CHECK_EQ(c.c.x[0], 0xBADBADBADBAD0000u); }
    // Where x8 says, and x0 is the first argument all the same.
    Matrix m;
    { Call c; c.x(8, address(&m)), c.w(0, uint32_t(-6)), c.x(1, 7); c.run<&r_matrix>(); CHECK(m.m[0] == -6 && m.m[1] == 0 && m.m[15] == 7); }
    alignas(Handle) uint8_t place[sizeof(Handle)];                          // a class with a destructor too, however small: made there, not copied there
    { Call c; c.x(8, address(place)); c.run<&r_handle>(); CHECK_EQ(peek<int32_t>(address(place)), 12); }
}

// ---- kinds of functions
struct Counter {
    int32_t n;
    int32_t add(int32_t by) { return n += by; }
    int32_t get() const noexcept { return n; }
    Matrix grow(A64Context& c, float by) { Matrix m{}; m.m[0] = by + float(n) + float(c.x[1] & 0xF); return m; }
    static int32_t twice(int32_t v) noexcept { return 2 * v; }
};
static int32_t with_context(A64Context& c, int32_t a) { return int32_t(c.x[1]) - a; }
static uint64_t late_context(int32_t a, const A64Context& c, int32_t b) { return uint64_t(a + b) + (c.x[0] == 0xFFFFFFFF00000003 ? 100 : 0); }
TEST_CASE(kinds_of_functions) {
    Counter counter{40};
    { Call c; c.x(0, address(&counter)), c.w(1, 2); c.run<&Counter::add>(); CHECK(uint32_t(c.c.x[0]) == 42 && counter.n == 42); }
    { Call c; c.x(0, address(&counter)); c.run<&Counter::get>(); CHECK_EQ(uint32_t(c.c.x[0]), 42u); }
    { Call c; c.w(0, 21); c.run<&Counter::twice>(); CHECK_EQ(uint32_t(c.c.x[0]), 42u); }
    Matrix m;                                                               // `this` stays in x0 when the result goes through x8
    { Call c; c.x(0, address(&counter)), c.x(8, address(&m)), c.x(1, 5), c.s(0, 0.5f); c.run<&Counter::grow>(); CHECK_EQ(m.m[0], 47.5f); }
    { Call c; c.w(0, 3), c.x(1, 10); c.run<&with_context>(); CHECK_EQ(int32_t(c.c.x[0]), 7); }      // the context is no argument, wherever it stands
    { Call c; c.w(0, 3), c.w(1, 4); c.run<&late_context>(); CHECK_EQ(c.c.x[0], 107u); }
}

TEST_MAIN_BEGIN
RUN(narrow_integers);
RUN(ninth_integer);
RUN(both_kinds);
RUN(ninth_float);
RUN(small_structures);
RUN(no_structure_is_split);
RUN(sixteen_byte_alignment);
RUN(homogeneous);
RUN(homogeneous_on_the_stack);
RUN(structures_by_address);
RUN(results);
RUN(kinds_of_functions);
TEST_MAIN_END
