#include "guest.h"

#include "layout.hpp"
#include "legacy/x86/guest_host.hpp"
#include "unit.hpp"

#include <array>
#include <iterator>
#include <utility>

using namespace x86_test;
using namespace x87_guest;
using x87_test::kInfinity;

namespace {

uint32_t word(float v) { return std::bit_cast<uint32_t>(v); }
uint32_t low(double v) { return uint32_t(std::bit_cast<uint64_t>(v)); }
uint32_t high(double v) { return uint32_t(std::bit_cast<uint64_t>(v) >> 32); }
double real_at(const GuestHost& g, uint32_t address) { return x86_ram_load<double>(g.memory->base(), address); }
uint16_t half_at(const GuestHost& g, uint32_t address) { return x86_ram_load<uint16_t>(g.memory->base(), address); }

// What a function that returns float or double leaves in st0. The stack is empty before and after.
double answer(GuestHost& g, const char* name, std::initializer_list<uint32_t> arguments) {
    CHECK_EQ(g.ctx.fempty, 0xFF);
    g.call(name, arguments);
    const double v = x87_get(g.ctx, 0);
    x87_pop(g.ctx);
    CHECK_EQ(g.ctx.fempty, 0xFF);
    return v;
}

void expressions(GuestHost& g) {
    CHECK_BITS(answer(g, "expression", {word(1.5f), word(2), word(3), word(-0.25f)}), 3.5 * 2.75);
    CHECK_BITS(answer(g, "expression", {word(0.1f), word(0.2f), word(0.3f), word(0.4f)}), (double(0.1f) + 0.2f) * (double(0.3f) + 0.4f));
    // At 53 bits a product is not its own copy in memory; at 24 bits, where Direct3D leaves the unit, it is.
    const uint32_t k = word(1 / 255.0f), n = word(96);
    CHECK_EQ(g.call("same_as_stored", {n, k}), 0u);
    g.call("set_control", {0x007F});
    CHECK_EQ(g.ctx.fcw, 0x007F);
    CHECK_EQ(g.call("same_as_stored", {n, k}), 1u);
    CHECK_BITS(answer(g, "expression", {word(0.1f), word(0.2f), word(0.3f), word(0.4f)}), double((0.1f + 0.2f) * (0.3f + 0.4f)));
    CHECK_BITS(answer(g, "expression", {word(1e30f), 0, word(1e30f), 0}), 0x1.3e9e4ep+199);
    g.call("set_control", {0x027F});
    for (const uint64_t v : {0x7FFFFFFFFFFFFFFFull, 0x8000000000000001ull, 0x7FF0000000000001ull, 0x0123456789ABCDEFull}) {
        g.put(kTemporary, uint32_t(v));
        g.put(kTemporary + 4, uint32_t(v >> 32));
        g.call("copy64", {kTemporary, kMisc});
        CHECK(g.get(kMisc) == uint32_t(v) && g.get(kMisc + 4) == uint32_t(v >> 32));
    }
}

void orders(GuestHost& g) {
    const double nan = std::numeric_limits<double>::quiet_NaN();
    const struct { double a, b; uint32_t order, flags; double less; } rows[] = {
        {1, 2, 1, 0x001, 1}, {2, 1, 4, 0x002, 1}, {3, 3, 2, 0x100, 3}, {-0.0, 0.0, 2, 0x100, -0.0}, {-kInfinity, -1e300, 1, 0x001, -kInfinity}, {nan, 1, 8, 0x301, nan}, {1, nan, 8, 0x301, 1}, {nan, nan, 8, 0x301, nan},
    };
    for (const auto& r : rows) {
        CHECK_EQ(g.call("order", {low(r.a), high(r.a), low(r.b), high(r.b)}), r.order);
        CHECK_EQ(g.call("order_sahf", {low(r.a), high(r.a), low(r.b), high(r.b)}), r.order);
        CHECK_EQ(g.call("order_flags", {low(r.a), high(r.a), low(r.b), high(r.b)}), r.flags);
        CHECK_BITS(real_at(g, kTemporary), r.less);
        CHECK_EQ(g.ctx.fempty, 0xFF);
    }
}

void casts(GuestHost& g) {
    const struct { double v; int64_t cut; int32_t nearest; } rows[] = {{2.5, 2, 2}, {-2.5, -2, -2}, {3.5, 3, 4}, {-0.75, 0, -1}, {4294967295.0, 4294967295ll, INT32_MIN}, {-1e15, -1000000000000000ll, INT32_MIN},
                                                                    {1e300, INT64_MIN, INT32_MIN}, {1e9 + 0.25, 1000000000, 1000000000}};
    for (const auto& r : rows) {
        const uint32_t eax = g.call("cast", {low(r.v), high(r.v)});
        CHECK_EQ(int64_t(uint64_t(g.ctx.edx.u32) << 32 | eax), r.cut);
        CHECK_EQ(g.ctx.fcw, 0x027F);                                                          // as it was
        CHECK_EQ(int32_t(g.call("round_near", {low(r.v), high(r.v)})), r.nearest);
    }
}

void library(GuestHost& g) {
    for (const auto& [a, b] : {std::pair{17.5, 5.0}, std::pair{-1e300, 3.0}, std::pair{1e15, 0.1}, std::pair{1.0, 7.0}}) CHECK_BITS(answer(g, "modulo", {low(a), high(a), low(b), high(b)}), std::fmod(a, b));
    for (const auto& [x, y, r] : {std::array{2.0, 10.0, 1024.0}, std::array{10.0, -2.0, 0.01}, std::array{2.0, 0.5, 1.4142135623730951}}) CHECK_NEAR(answer(g, "power", {low(x), high(x), low(y), high(y)}), r, r * 4e-15);
    const double angle = 0.7;
    g.call("polar", {low(angle), high(angle)});
    CHECK_BITS(real_at(g, kMisc), 0.7648421872844885);
    CHECK_BITS(real_at(g, kMisc + 8), 0.644217687237691);
    CHECK_BITS(real_at(g, kMisc + 16), 0.8422883804630794);
    CHECK_NEAR(real_at(g, kMisc + 24), angle, 2e-16);
    CHECK_BITS(real_at(g, kMisc + 32), 0.644217687237691);
    CHECK_BITS(real_at(g, kMisc + 40), 0.7648421872844885);
    CHECK_EQ(g.ctx.fempty, 0xFF);
}

void forms(GuestHost& g) {
    g.call("forms");
    const auto calculate = [](int digit, double d, double s) {
        switch (digit) { case 0: return d + s; case 1: return d * s; case 4: return d - s; case 5: return s - d; case 6: return d / s; default: return s / d; }
    };
    uint32_t out = kForms;
    for (int row = 0; row < 7; ++row) {
        for (const Operation& o : kOperations) {
            // DC and DE have st1 as the destination, and there the digits of fsub and fsubr, and of fdiv and fdivr, change places.
            const bool to_st1 = row == 1 || row == 2;
            const int digit = to_st1 && o.digit >= 4 ? o.digit ^ 1 : o.digit;
            const double r = to_st1 ? calculate(digit, 2, 7) : calculate(digit, 7, row == 0 ? 2 : 3);
            const double st0 = row == 1 ? 7 : r, st1 = row == 1 ? r : 2;
            if (std::bit_cast<uint64_t>(real_at(g, out)) != std::bit_cast<uint64_t>(st0)) std::printf("  row %d, %s\n", row, o.name);
            CHECK_BITS(real_at(g, out), st0);
            if (row != 2) CHECK_BITS(real_at(g, out + 8), st1);
            out += 16;
        }
    }
    CHECK_EQ(g.ctx.fempty, 0xFF);
}

void compares(GuestHost& g) {
    g.call("compares");
    static constexpr uint16_t kExpected[] = {0x3000, 0x3800, 0x0000, 0x3000, 0x3800, 0x0000, 0x3000, 0x3800, 0x3000, 0x3800, 0x3000, 0x3800, 0x3000, 0x3800, 0x3100, 0x3600, 0x3100, 0x3800, 0x3800, 0x3000};
    for (uint32_t n = 0; n < std::size(kExpected); ++n) {
        if (half_at(g, kCompares + 2 * n) != kExpected[n]) std::printf("  compare %u\n", unsigned(n));
        CHECK_EQ(half_at(g, kCompares + 2 * n), kExpected[n]);
    }
}

void rest(GuestHost& g) {
    x87_fninit(g.ctx);
    g.ctx.fcw = 0x027F;
    g.call("rest");
    const auto at = [&](uint32_t n) { return real_at(g, kMisc + 8 * n); };
    const double constants[] = {1, kX87L2T, kX87L2E, kX87Pi, kX87Lg2, kX87Ln2, 0};
    for (uint32_t n = 0; n < 7; ++n) CHECK_BITS(at(n), constants[n]);
    CHECK_BITS(at(7), std::sqrt(7.0));
    CHECK(at(8) == 1.75 && at(9) == 2);
    CHECK_BITS(at(10), -1.0);
    CHECK_BITS(at(11), 2.0);
    CHECK_BITS(at(12), 3.0);
    CHECK(half_at(g, kMisc + 8 * 13) == 3 && g.get(kMisc + 8 * 13 + 4) == 3);
    CHECK_EQ(half_at(g, kMisc + 8 * 14), 3);
    CHECK(g.get(kMisc + 8 * 15) == 0x2168C000u && g.get(kMisc + 8 * 15 + 4) == 0xC90FDAA2u && half_at(g, kMisc + 8 * 16) == 0x4000);
    CHECK_BITS(at(17), kX87Pi);
    CHECK(g.get(kMisc + 8 * 18) == 7 && g.get(kMisc + 8 * 18 + 4) == 0 && half_at(g, kMisc + 8 * 19) == 0);
    CHECK_BITS(at(20), 7.0);
    CHECK_BITS(at(21), 7.0);
    int full = 0;
    for (int n = 0; n < 8; ++n) full += (half_at(g, kImages + 8) >> 2 * n & 3) != 3;           // the environment was written after ffree st1
    CHECK_EQ(full, 1);
    CHECK(at(22) == 7 && at(23) == 7);
    CHECK_EQ(half_at(g, kMisc + 8 * 24) & 0xC7FF, 0x0100);                                      // C0 is the quotient 4 of fprem1; no flag
    CHECK_EQ(g.get(kMisc + 8 * 25), 0x1F80u);
    static constexpr double kMoved[] = {7, 2, 2, 2, 2, 7, 7, 7};                                // with ZF and PF set and CF clear
    for (uint32_t n = 0; n < 8; ++n) CHECK_BITS(at(26 + n), kMoved[n]);
    CHECK_EQ(g.ctx.fsw & 0xFF, 0);
    CHECK_EQ(g.ctx.fempty, 0xFF);
}

void images(GuestHost& g) {
    g.call("images");
    CHECK_BITS(real_at(g, kMisc), 7.0);
    CHECK_BITS(real_at(g, kMisc + 8), 2.0);
    CHECK_EQ(half_at(g, kMisc + 16), 0x0A7F);
    CHECK_EQ(half_at(g, kMisc + 18), 0);
    CHECK_EQ(half_at(g, kImages + 0x20 + 8), 0x0FFF);                                           // fnsave: st0 is register 6
    CHECK_EQ(half_at(g, kImages + 0x20 + 28 + 8), 0x4001);                                      // 7 = 1.75 * 2^2
    CHECK_EQ(half_at(g, kImages + 0x90 + 4), 0x0FFF);
    CHECK_EQ(half_at(g, kImages + 0x90 + 14 + 18), 0x4000);                                     // 2
    CHECK_EQ(g.memory->base()[kImages + 0x100 + 4], 0xC0);
    CHECK_EQ(g.get(kImages + 0x100 + 0x18), 0x1F80u);
}

}  // namespace

int main(int argc, char** argv) {
    if (argc < 2) return 2;
    GuestHost g;
    if (!g.open(argv[1], guest_module)) return 1;
    const uint32_t esp = g.ctx.esp.u32;
    expressions(g);
    orders(g);
    casts(g);
    library(g);
    forms(g);
    compares(g);
    g.ctx.fcw = 0x027F;
    rest(g);
    images(g);
    g.call("every");
    CHECK(g.ctx.fcw == 0x037F && g.ctx.fsw == 0 && g.ctx.fempty == 0xFF);
    CHECK_EQ(g.ctx.esp.u32, esp);
    std::printf("%d checks, %d failures\n", nue_test::checks(), nue_test::failures());
    return nue_test::failures() ? 1 : 0;
}
