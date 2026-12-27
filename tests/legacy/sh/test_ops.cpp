// The integer operations and the status registers against arithmetic done another way: wider numbers, whole divisions, and cases worked out by hand from the processor's description.
#include "nue_legacy/sh/ops/integer.hpp"
#include "nue_legacy/sh/ops/status.hpp"
#include "nue_test.h"

using namespace nue::legacy::sh;
using namespace nue::legacy::sh::ops;

static uint32_t next(uint32_t& state) { state ^= state << 13; state ^= state >> 17; state ^= state << 5; return state; }
static const uint32_t kEdges[] = {0, 1, 2, 0x7F, 0x80, 0xFF, 0x7FFF, 0x8000, 0xFFFF, 0x10000, 0x7FFFFFFF, 0x80000000, 0x80000001, 0xFFFFFFFE, 0xFFFFFFFF};

TEST_CASE(carry_borrow_overflow) {
    Context ctx;
    for (uint32_t a : kEdges) for (uint32_t b : kEdges) for (uint32_t t = 0; t < 2; ++t) {
        ctx.t = t;
        const uint64_t sum = uint64_t(a) + b + t;
        CHECK(integer::addc(ctx, a, b) == uint32_t(sum) && ctx.t == uint32_t(sum >> 32));
        ctx.t = t;
        CHECK(integer::subc(ctx, a, b) == uint32_t(a - b - t) && ctx.t == uint32_t(uint64_t(b) + t > a));
        const int64_t wide = int64_t(int32_t(a)) + int32_t(b), less = int64_t(int32_t(a)) - int32_t(b);
        CHECK(integer::addv(ctx, a, b) == uint32_t(wide) && ctx.t == uint32_t(wide != int32_t(wide)));
        CHECK(integer::subv(ctx, a, b) == uint32_t(less) && ctx.t == uint32_t(less != int32_t(less)));
    }
    ctx.t = 1;
    CHECK_EQ(integer::negc(ctx, 0), 0xFFFFFFFFu);
    CHECK_EQ(ctx.t, 1u);
}

TEST_CASE(shifts) {
    CHECK_EQ(integer::shad(0x80000001, 1), 2u);
    CHECK_EQ(integer::shad(0x80000000, uint32_t(-4)), 0xF8000000u);
    CHECK_EQ(integer::shad(0x80000000, uint32_t(-32)), 0xFFFFFFFFu);                           // the low five bits are 0
    CHECK_EQ(integer::shad(0x7FFFFFFF, uint32_t(-32)), 0u);
    CHECK_EQ(integer::shad(1, 32), 1u);
    CHECK_EQ(integer::shld(0x80000000, uint32_t(-31)), 1u);
    CHECK_EQ(integer::shld(0x80000000, uint32_t(-32)), 0u);
    Context ctx;
    ctx.t = 1;
    CHECK(integer::rotcl(ctx, 0x80000000) == 1u && ctx.t == 1);
    CHECK(integer::rotcr(ctx, 0x00000002) == 0x80000001u && ctx.t == 0);
    CHECK_EQ(integer::swap_b(0x11223344), 0x11224433u);
    CHECK_EQ(integer::swap_w(0x11223344), 0x33441122u);
    CHECK(integer::cmp_str(0x11223344, 0xFF22FFFF) && !integer::cmp_str(0x11223344, 0x22334411));
}

// A division as compilers write it: div0u or div0s, then 32 times rotcl of the low half and div1.
static uint32_t divide_unsigned(uint32_t dividend, uint32_t divisor, uint32_t* remainder) {
    Context ctx;
    uint32_t high = 0, low = dividend;
    integer::div0u(ctx);
    for (int i = 0; i < 32; ++i) { low = integer::rotcl(ctx, low); high = integer::div1(ctx, high, divisor); }
    low = integer::rotcl(ctx, low);
    if (high >> 31) high += divisor;                               // the last step of a non-restoring division
    *remainder = high;
    return low;
}
static int32_t divide_signed(int32_t dividend, int32_t divisor) {  // the sequence of the SH-1/SH-2 manual for 32 / 32 bits, signed
    Context ctx;
    const uint32_t m = uint32_t(divisor);
    uint32_t low = uint32_t(dividend), scratch = low;
    scratch = integer::rotcl(ctx, scratch);                        // T = sign of the dividend
    uint32_t high = integer::subc(ctx, 0, 0);                      // extended with it; T stays
    low = integer::subc(ctx, low, 0);                              // one's complement when negative
    integer::div0s(ctx, high, m);
    for (int i = 0; i < 32; ++i) { low = integer::rotcl(ctx, low); high = integer::div1(ctx, high, m); }
    low = integer::rotcl(ctx, low);
    return int32_t(integer::addc(ctx, low, 0));
}

TEST_CASE(division) {
    uint32_t state = 0x12345678, rest = 0;
    for (int i = 0; i < 20000; ++i) {
        const uint32_t a = next(state), b = (next(state) >> (i % 31) >> 1) | 1;               // the sequence is for divisors below 2^31
        const uint32_t q = divide_unsigned(a, b, &rest);
        if (q != a / b || rest != a % b) { CHECK_EQ(q, a / b); CHECK_EQ(rest, a % b); break; }
        const int32_t x = int32_t(next(state)) >> (i % 20), y = int32_t(b >> 1) * (i & 1 ? -1 : 1);
        if (y != 0 && divide_signed(x, y) != x / y) { CHECK_EQ(divide_signed(x, y), x / y); break; }
    }
    CHECK_EQ(divide_unsigned(100, 7, &rest), 14u);
    CHECK_EQ(rest, 2u);
}

TEST_CASE(products) {
    Context ctx;
    integer::dmuls_l(ctx, 0xFFFFFFFF, 2);
    CHECK(ctx.mach == 0xFFFFFFFFu && ctx.macl == 0xFFFFFFFEu);
    integer::dmulu_l(ctx, 0xFFFFFFFF, 2);
    CHECK(ctx.mach == 1u && ctx.macl == 0xFFFFFFFEu);
    integer::mac_w(ctx, 0xFFFF, 1);                                // - 1
    CHECK(ctx.mach == 1u && ctx.macl == 0xFFFFFFFDu);
    ctx.s = 1;
    ctx.mach = 0x10;
    ctx.macl = 0x7FFFFFF0;
    integer::mac_w(ctx, 0x7FFF, 0x7FFF);
    CHECK(ctx.mach == 0x11u && ctx.macl == 0x7FFFFFFFu);           // kept within 32 bits, and bit 0 of MACH says so
    ctx.mach = 0;
    ctx.macl = 0x80000005;
    integer::mac_w(ctx, 0x8000, 0x7FFF);
    CHECK(ctx.mach == 1u && ctx.macl == 0x80000000u);
    ctx.mach = 0x00007FFF;
    ctx.macl = 0xFFFFFFFF;
    integer::mac_l(ctx, 1, 1);
    CHECK(ctx.mach == 0x00007FFFu && ctx.macl == 0xFFFFFFFFu);     // 48 bits
    ctx.mach = 0xFFFF8000;
    ctx.macl = 0;
    integer::mac_l(ctx, 0xFFFFFFFF, 1);
    CHECK(ctx.mach == 0xFFFF8000u && ctx.macl == 0u);
    ctx.s = 0;
    ctx.mach = 0xFFFFFFFF;
    ctx.macl = 0xFFFFFFFF;
    integer::mac_l(ctx, 1, 1);
    CHECK(ctx.mach == 0u && ctx.macl == 0u);
}

TEST_CASE(status_register) {
    Context ctx;
    for (unsigned i = 0; i < 16; ++i) ctx.r[i] = i;
    status::write_sr<Profile::sh2>(ctx, 0xFFFFFFFF);
    CHECK_EQ(status::read_sr(ctx), 0x3F3u);
    CHECK_EQ(ctx.r[0], 0u);
    CHECK_EQ(status::interrupt_mask(ctx), 15u);
    status::write_sr<Profile::sh4>(ctx, kSrMd | kSrRb | kSrT);
    CHECK_EQ(status::read_sr(ctx), kSrMd | kSrRb | kSrT);
    for (unsigned i = 0; i < 8; ++i) { CHECK_EQ(ctx.r[i], 0u); CHECK_EQ(ctx.bank[i], i); }
    CHECK_EQ(ctx.r[8], 8u);
    status::write_sr<Profile::sh4>(ctx, kSrRb);                    // the bank counts only in privileged mode
    CHECK_EQ(ctx.r[3], 3u);
}

TEST_CASE(floating_point_status) {
    Context ctx;
    for (unsigned i = 0; i < 16; ++i) { ctx.fr[i] = i; ctx.xf[i] = 100 + i; }
    volatile float one = 1, three = 3;
    status::write_fpscr(ctx, 0x00040001);
    volatile float third = one / three;                            // volatile: the division stays between the two changes of mode
    CHECK_EQ(ctx.fr[2], 2u);
    status::write_fpscr(ctx, 0);
    volatile float usual = one / three;
    const float copies[2] = {third, usual};
    uint32_t a, b;
    std::memcpy(&a, &copies[0], 4);
    std::memcpy(&b, &copies[1], 4);
    CHECK_EQ(a, 0x3EAAAAAAu);                                      // towards zero, as the chip starts
    CHECK_EQ(b, 0x3EAAAAABu);
    status::write_fpscr(ctx, 0xFFFFFFFF & ~kFpscrModes);
    CHECK_EQ(ctx.fpscr, kFpscrBits & ~kFpscrModes);
    CHECK_EQ(ctx.fr[2], 102u);
    CHECK_EQ(ctx.xf[2], 2u);
    status::write_fpscr(ctx, 0x00040000);                          // small numbers are zero, as operand and as result
    volatile float tiny = 1e-40f, small = 1e-30f, large = 1e10f;
    volatile float zero = tiny * large, product = small * small;
    status::write_fpscr(ctx, 0);
    CHECK(zero == 0.0f);
    CHECK(product == 0.0f);
}

TEST_MAIN_BEGIN
RUN(carry_borrow_overflow);
RUN(shifts);
RUN(division);
RUN(products);
RUN(status_register);
RUN(floating_point_status);
TEST_MAIN_END
