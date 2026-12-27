// An x87 unit with nothing around it, for the tests of the helpers.
#pragma once
#include "nue_legacy/x86/function_table.hpp"
#include "nue_legacy/x86/x87.h"
#include "nue_test.h"

#include <cmath>

namespace x87_test {
using namespace nue::legacy::x86;

struct Unit {
    FunctionTable functions;
    Machine machine;
    X86Context ctx;

    explicit Unit(uint16_t control = 0x027F) {
        x86_init(ctx, nullptr, functions, machine);
        x87_fldcw(ctx, control);
    }
    Unit(const Unit&) = delete;
    Unit& operator=(const Unit&) = delete;
    int depth() const { return 8 - __builtin_popcount(ctx.fempty); }
    void clear() { x87_fninit(ctx); ctx.fcw = 0x027F; }
    // One operand, one instruction, its result.
    template <class F> double one(uint16_t control, double st0, F instruction) {
        clear();
        x87_fldcw(ctx, control);
        x87_push(ctx, st0);
        instruction(ctx);
        return x87_get(ctx, 0);
    }
    template <class F> double two(uint16_t control, double st1, double st0, F instruction) {
        clear();
        x87_fldcw(ctx, control);
        x87_push(ctx, st1);
        x87_push(ctx, st0);
        instruction(ctx);
        return x87_get(ctx, 0);
    }
};

inline uint64_t bits(double v) { return std::bit_cast<uint64_t>(v); }
inline double real(uint64_t v) { return std::bit_cast<double>(v); }
inline constexpr double kInfinity = std::numeric_limits<double>::infinity();
inline const double kDefault = std::bit_cast<double>(0xFFF8000000000000ull);              // what an invalid operation gives

struct Random {                                                                              // splitmix64, as in make_table.py
    uint64_t state;
    uint64_t next() {
        uint64_t z = state += 0x9E3779B97F4A7C15ull;
        z = (z ^ z >> 30) * 0xBF58476D1CE4E5B9ull;
        z = (z ^ z >> 27) * 0x94D049BB133111EBull;
        return z ^ z >> 31;
    }
    double real(int low, int high, bool sign = true) {                                      // any significand, an exponent of [low, high]
        const uint64_t a = next(), b = next();
        return x87_test::real((sign ? b >> 63 << 63 : 0) | uint64_t(1023 + low + int(b % uint64_t(high - low + 1))) << 52 | a >> 12);
    }
    uint32_t below(uint32_t n) { return uint32_t(next() % n); }
};

}  // namespace x87_test

// Bit for bit: -0 is not 0, and a NaN is equal to itself.
#define CHECK_BITS(a, b) \
    do { ++nue_test::checks(); const double va_ = (a), vb_ = (b); if (x87_test::bits(va_) != x87_test::bits(vb_)) { ++nue_test::failures(); \
         std::printf("  FAIL %s:%d: %s == %s (%.17g %016llx vs %.17g %016llx)\n", __FILE__, __LINE__, #a, #b, va_, (unsigned long long)x87_test::bits(va_), vb_, \
                     (unsigned long long)x87_test::bits(vb_)); } } while (0)
