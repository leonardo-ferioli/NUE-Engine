// alu.h over a list of edges, against a second way to say the same: shifts one bit at a time, sums and products in 64 bits, a loop that counts zeros.
#include "nue_legacy/arm/a32/alu.h"
#include "nue_test.h"

#include <initializer_list>

using namespace nue::legacy::arm;

static constexpr uint32_t kEdges[] = {0, 1, 2, 3, 0x7F, 0x80, 0xFF, 0x7FFF, 0x8000, 0x8001, 0xFFFF, 0x10000, 0x12345678, 0x3FFFFFFF, 0x40000000, 0x7FFFFFFE, 0x7FFFFFFF,
                                       0x80000000, 0x80000001, 0x80008000, 0x7FFF7FFF, 0xAAAAAAAA, 0xC0000000, 0xFFFF0000, 0xFFFF7FFF, 0xFFFF8000, 0xFFFFFFFE, 0xFFFFFFFF};

enum Kind { Left, Right, Signed, Turn };
// The shifter as the processor's manual draws it: one place at a time, the carry is the bit that fell out last. No step leaves the carry alone.
static uint32_t slowly(Kind kind, uint32_t v, uint32_t n, uint32_t& carry) {
    for (uint32_t k = 0; k < n; ++k) {
        switch (kind) {
            case Left: carry = v >> 31; v = v + v; break;
            case Right: carry = v % 2; v /= 2; break;
            case Signed: carry = v % 2; v = v / 2 + (v & 0x80000000); break;
            case Turn: carry = v % 2; v = v / 2 + carry * 0x80000000; break;
        }
    }
    return v;
}

TEST_CASE(shifts) {
    for (const uint32_t v : kEdges) {
        for (uint32_t n = 0; n < 256; ++n) {                                // the low byte of a register
            for (const uint32_t before : {0u, 1u}) {
                uint32_t want = before, got = before;
                CHECK_EQ(a32_lsl_c(v, n, got), slowly(Left, v, n, want));
                CHECK_EQ(got, want);
                want = got = before;
                CHECK_EQ(a32_lsr_c(v, n, got), slowly(Right, v, n, want));
                CHECK_EQ(got, want);
                want = got = before;
                CHECK_EQ(a32_asr_c(v, n, got), slowly(Signed, v, n, want));
                CHECK_EQ(got, want);
                want = got = before;
                CHECK_EQ(a32_ror_c(v, n, got), slowly(Turn, v, n, want));
                CHECK_EQ(got, want);
            }
            uint32_t carry = 0;
            CHECK_EQ(a32_lsl(v, n), slowly(Left, v, n, carry));
            CHECK_EQ(a32_lsr(v, n), slowly(Right, v, n, carry));
            CHECK_EQ(a32_asr(v, n), slowly(Signed, v, n, carry));
            CHECK_EQ(a32_ror(v, n), slowly(Turn, v, n, carry));
        }
        for (const uint32_t before : {0u, 1u}) {
            uint32_t carry = before;
            CHECK_EQ(a32_rrx(v, before), v / 2 + before * 0x80000000);
            CHECK_EQ(a32_rrx_c(v, carry), v / 2 + before * 0x80000000);
            CHECK_EQ(carry, v % 2);
        }
    }
}

TEST_CASE(sums) {
    for (const uint32_t a : kEdges) {
        for (const uint32_t b : kEdges) {
            for (const uint32_t c : {0u, 1u}) {
                const A32Sum add = a32_add(a, b, c), take = a32_add(a, ~b, c);          // take: a - b - !c
                const int64_t sum = int64_t(int32_t(a)) + int32_t(b) + c, difference = int64_t(int32_t(a)) - int32_t(b) - (1 - int64_t(c));
                CHECK_EQ(add.value, uint32_t(sum));
                CHECK_EQ(add.carry, uint32_t(uint64_t(a) + b + c > 0xFFFFFFFFull));
                CHECK_EQ(add.overflow, uint32_t(sum > INT32_MAX || sum < INT32_MIN));
                CHECK_EQ(take.value, uint32_t(difference));
                CHECK_EQ(take.carry, uint32_t(uint64_t(a) >= uint64_t(b) + (1 - c)));    // no borrow
                CHECK_EQ(take.overflow, uint32_t(difference > INT32_MAX || difference < INT32_MIN));
            }
            const A32Sum sub = a32_sub(a, b), same = a32_add(a, ~b, 1);
            CHECK(sub.value == a - b && sub.value == same.value && sub.carry == same.carry && sub.overflow == same.overflow);
        }
    }
}

static int64_t limit(int64_t v, bool& hit) {
    if (v > 0x7FFFFFFF) { hit = true; return 0x7FFFFFFF; }
    if (v < -0x80000000ll) { hit = true; return -0x80000000ll; }
    return v;
}
TEST_CASE(saturation) {
    for (const uint32_t m : kEdges) {
        for (const uint32_t n : kEdges) {
            const int64_t a = int32_t(m), b = int32_t(n);
            for (const uint32_t before : {0u, 1u}) {                        // the flag is set and never cleared
                bool hit = before;
                uint32_t q = before;
                CHECK_EQ(a32_qadd(m, n, q), uint32_t(limit(a + b, hit)));
                CHECK_EQ(q, uint32_t(hit));
                hit = q = before;
                CHECK_EQ(a32_qsub(m, n, q), uint32_t(limit(a - b, hit)));
                CHECK_EQ(q, uint32_t(hit));
                hit = q = before;
                const int64_t twice = limit(b * 2, hit);
                CHECK_EQ(a32_qdadd(m, n, q), uint32_t(limit(a + twice, hit)));
                CHECK_EQ(q, uint32_t(hit));
                hit = before;
                q = before;
                CHECK_EQ(a32_qdsub(m, n, q), uint32_t(limit(a - limit(b * 2, hit), hit)));
                CHECK_EQ(q, uint32_t(hit));
            }
        }
    }
}

TEST_CASE(halves) {
    CHECK_EQ(a32_low(0x12348000), -32768);
    CHECK_EQ(a32_low(0xFFFF7FFF), 32767);
    CHECK_EQ(a32_high(0x80007FFF), -32768);
    CHECK_EQ(a32_high(0x7FFF8000), 32767);
    CHECK_EQ(a32_mulw(0x80000000, -32768), 0x40000000);
    CHECK_EQ(a32_mulw(0xFFFFFFFF, 1), -1);                                  // -1 / 65536, rounded down
    for (const uint32_t m : kEdges) {
        for (const uint32_t n : kEdges) {
            const int64_t low = int64_t(m % 0x10000) - (m & 0x8000 ? 0x10000 : 0), high = (int64_t(int32_t(m)) - int64_t(m % 0x10000)) / 0x10000;
            CHECK_EQ(int64_t(a32_low(m)), low);
            CHECK_EQ(int64_t(a32_high(m)), high);
            const int64_t wide = int64_t(int32_t(n)) * low, rounded = wide >= 0 ? wide / 0x10000 : -((-wide + 0xFFFF) / 0x10000);
            CHECK_EQ(int64_t(a32_mulw(n, a32_low(m))), rounded);
            bool hit = false;
            uint32_t q = 0;
            const int64_t sum = low * high + int32_t(n);
            limit(sum, hit);
            CHECK_EQ(a32_accumulate(a32_low(m) * a32_high(m), n, q), uint32_t(sum));
            CHECK_EQ(q, uint32_t(hit));
        }
    }
}
TEST_CASE(zeros) {
    for (const uint32_t v : kEdges) {
        uint32_t n = 0;
        while (n < 32 && !(v & 0x80000000u >> n)) ++n;
        CHECK_EQ(a32_clz(v), n);
    }
}

TEST_MAIN_BEGIN
RUN(shifts);
RUN(sums);
RUN(saturation);
RUN(halves);
RUN(zeros);
TEST_MAIN_END
