// Shifts and rotates against one bit at a time: every corner value, counts 0 to 40 (the processor takes them modulo 32), CF both ways.
#include "ops.hpp"

using namespace ops_test;

enum Kind { Shl, Shr, Sar, Rol, Ror, Rcl, Rcr, Shld, Shrd };
static const char* const kNames[] = {"shl", "shr", "sar", "rol", "ror", "rcl", "rcr", "shld", "shrd"};

template <class T> static T run(Kind kind, X86Flags& f, T a, T b, uint32_t count) {
    constexpr uint32_t kAll = X86_ARITHMETIC;
    switch (kind) {
    case Shl: return x86_shl<kAll, T>(f, a, count);
    case Shr: return x86_shr<kAll, T>(f, a, count);
    case Sar: return x86_sar<kAll, T>(f, a, count);
    case Rol: return x86_rol<kAll, T>(f, a, count);
    case Ror: return x86_ror<kAll, T>(f, a, count);
    case Rcl: return x86_rcl<kAll, T>(f, a, count);
    case Rcr: return x86_rcr<kAll, T>(f, a, count);
    default: break;
    }
    if constexpr (sizeof(T) >= 2) return kind == Shld ? x86_shld<kAll, T>(f, a, b, count) : x86_shrd<kAll, T>(f, a, b, count);
    return a;
}

// One step: the bit that leaves goes to CF, and the instruction decides which bit comes in.
template <class T> static void step(Kind kind, T& a, T& b, uint32_t& cf) {
    const T kTop = T(T(1) << (sizeof(T) * 8 - 1));
    const uint32_t high = (a & kTop) != 0, low = a & 1, b_high = (b & kTop) != 0, b_low = b & 1;
    const bool left = kind == Shl || kind == Rol || kind == Rcl || kind == Shld;
    const uint32_t in = kind == Rol ? high : kind == Ror ? low : kind == Rcl || kind == Rcr ? cf : kind == Sar ? high : kind == Shld ? b_high : kind == Shrd ? b_low : 0;
    cf = left ? high : low;
    a = left ? T(a * 2 + in) : T(a / 2 + (in ? kTop : 0));
    b = left ? T(b * 2) : T(b / 2);
}

template <class T> static void all() {
    constexpr uint32_t kBits = sizeof(T) * 8;
    for (int k = Shl; k <= (sizeof(T) == 1 ? Rcr : Shrd); ++k) {
        const Kind kind = Kind(k);
        const bool rotates = kind == Rol || kind == Ror || kind == Rcl || kind == Rcr, two = kind == Shld || kind == Shrd;
        Compare compare(kNames[k]);
        for (const T a : corners<T>())
            for (const T other : two ? corners<T>() : std::vector<T>{0})
                for (const uint32_t before : {0u, uint32_t(X86_ARITHMETIC)})
                    for (uint32_t count = 0; count <= 40; ++count) {
                        const uint32_t steps = count % 32;
                        if (two && steps > kBits) continue;                                       // the manual promises nothing: `beyond`, below
                        T r = a, b = other;
                        X86Flags f = unpack(before), w = f;
                        for (uint32_t n = 0; n < steps; ++n) step<T>(kind, r, b, w.cf);
                        uint32_t mask = X86_ARITHMETIC;
                        if (steps) {
                            w.of = (value_of<T>(r) < 0) != (value_of<T>(a) < 0);                     // by one: whether the sign changed
                            if (steps > 1) mask &= ~uint32_t(X86_OF);
                            if (!rotates) {
                                set_result<T>(w, r);
                                mask &= ~uint32_t(X86_AF);
                                if (steps > kBits && kind != Sar) mask &= ~uint32_t(X86_CF);
                            }
                        }
                        const T got = run<T>(kind, f, a, other, count);
                        compare(a, two ? other * 64u + count : count, before, got, f, r, w, mask);
                    }
    }
}

TEST_CASE(by_steps) { all<uint8_t>(); all<uint16_t>(); all<uint32_t>(); }

// shld and shrd of 16 bits by more than 16: `a` comes in again behind `b`.
TEST_CASE(beyond) {
    X86Flags f;
    CHECK_EQ(unsigned(x86_shld<X86_ARITHMETIC, uint16_t>(f, 0x1234, 0xABCD, 20)), 0xBCD1u);
    CHECK_EQ(f.cf, 0u);                                                                            // the last bit out is the lowest of A
    CHECK_EQ(unsigned(x86_shrd<X86_ARITHMETIC, uint16_t>(f, 0x1234, 0xABCD, 20)), 0x4ABCu);
    CHECK_EQ(f.cf, 1u);                                                                            // the highest of D
}

TEST_MAIN_BEGIN
    RUN(by_steps);
    RUN(beyond);
TEST_MAIN_END
