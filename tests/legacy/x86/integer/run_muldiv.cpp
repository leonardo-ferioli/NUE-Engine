#include "run.hpp"

namespace integer_test {

void run_muldiv(Run& r) {
    X86Context& c = r.ctx();
    for (const uint32_t a : kCorners)
        for (const uint32_t b : kCorners) {
            const uint64_t wide = uint64_t(a) * b;
            CHECK_EQ(r.call("mul32", {a, b}), uint32_t(wide));
            CHECK(c.edx.u32 == uint32_t(wide >> 32) && c.ecx.l == (c.edx.u32 != 0));
            const int64_t s = int64_t(int32_t(a)) * int32_t(b);
            CHECK_EQ(r.call("imul32", {a, b}), uint32_t(s));
            CHECK(c.edx.u32 == uint32_t(uint64_t(s) >> 32) && c.ecx.l == (s != int32_t(s)));
            const uint32_t half = (a & 0xFFFF) * (b & 0xFFFF);
            CHECK_EQ(r.call("mul16", {a, b}), (a & 0xFFFF0000) | (half & 0xFFFF));
            CHECK_EQ(c.edx.u32, 0xABCD0000u | half >> 16);
            CHECK_EQ(r.call("imul8", {a, b}), (a & 0xFFFF0000) | (uint32_t(int8_t(a) * int8_t(b)) & 0xFFFF));
            CHECK_EQ(r.call("imul_forms", {a, b}), a * b * 0xFFFFFFF9u * 1000u);
            CHECK_EQ(r.call("imul16_forms", {a, b}), (a & 0xFFFF0000) | (a * b * uint32_t(-300) & 0xFFFF));
            r.machine.raised = 0;
            const uint32_t q = r.call("idiv32", {a, b});
            if (!b) CHECK(r.machine.raised == kStatusIntegerDivideByZero && q == a);
            else if (a == 0x80000000 && b == 0xFFFFFFFF) CHECK(r.machine.raised == kStatusIntegerOverflow && q == a);
            else CHECK(!r.machine.raised && q == uint32_t(int32_t(a) / int32_t(b)) && c.edx.u32 == uint32_t(int32_t(a) % int32_t(b)));
        }
    r.machine.raised = 0;
    CHECK_EQ(r.call("div64", {0x9ABCDEF0, 0x12345678, 0x87654321}), uint32_t(0x123456789ABCDEF0ull / 0x87654321));
    CHECK_EQ(c.edx.u32, uint32_t(0x123456789ABCDEF0ull % 0x87654321));
    CHECK_EQ(r.call("div16", {0x00123456, 0x100}), 0x00121234u);        // eax keeps its upper half
    CHECK_EQ(c.edx.u32, 0x56u);
    CHECK_EQ(r.call("idiv8", {uint32_t(-100) & 0xFFFF, 7}), (uint32_t(-14) & 0xFF) | (uint32_t(-2) & 0xFF) << 8);
    CHECK_EQ(r.machine.raised, 0u);
    CHECK_EQ(r.call("div64", {5, 7, 7}), 5u);                           // the quotient does not fit
    CHECK(r.machine.raised == kStatusIntegerOverflow && c.edx.u32 == 7);
    r.machine.raised = 0;
    CHECK_EQ(r.call("idiv8", {0x1000, 2}), 0x1000u);
    CHECK_EQ(r.machine.raised, uint32_t(kStatusIntegerOverflow));
    r.machine.raised = 0;
    CHECK_EQ(r.call("flags_over_a_fault", {0}), 1u);
    CHECK_EQ(r.machine.raised, uint32_t(kStatusIntegerDivideByZero));
    CHECK(r.machine.raised_at > r.guest.labels.at("flags_over_a_fault") && r.machine.raised_at < r.guest.labels.at("adjust"));
    for (uint32_t n = 0; n < 100; ++n) {
        CHECK_EQ(r.call("adjust", {n}), n);
        CHECK_EQ(c.ecx.u32, n / 10 * 256 + n % 10);
        const uint32_t a = n / 10 * 16 + n % 10, sum = n + 58;
        CHECK_EQ(r.call("add_decimal", {a, 0x58}), sum / 100 * 256 + sum % 100 / 10 * 16 + sum % 10);
    }
    r.machine.raised = 0;
    CHECK_EQ(r.call("aam_by_zero"), 0x1234u);
    CHECK_EQ(r.machine.raised, uint32_t(kStatusIntegerDivideByZero));
}

}  // namespace integer_test
