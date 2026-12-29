// Memory, 64-bit arithmetic, byte order, access masks. "console" marks what xbox_kernel_test_suite has from one.
#include "test_core.hpp"

using namespace core_test;

TEST_CASE(memory) {
    Console c;
    const uint32_t a = c.memory(64), b = c.memory(64);
    const auto same = [&](uint32_t at, const char* text) { return std::memcmp(c.k.ptr<char>(at), text, std::strlen(text)) == 0; };
    c.call("RtlFillMemory", {a, 10, 0xABCDEF23});           // a byte
    CHECK(same(a, "##########") && c.byte(a + 10) == 0);
    c.call("RtlFillMemory", {a, 0, 'x'});
    CHECK_EQ(c.byte(a), '#');
    c.call("RtlZeroMemory", {a + 2, 3});
    CHECK(c.byte(a + 1) == '#' && c.byte(a + 2) == 0 && c.byte(a + 4) == 0 && c.byte(a + 5) == '#');

    c.call("RtlFillMemoryUlong", {b, 15, 0x11223344});      // console: whole words only
    CHECK(c.word(b) == 0x11223344 && c.word(b + 8) == 0x11223344 && c.word(b + 12) == 0);
    CHECK_EQ(c.call("RtlCompareMemoryUlong", {b, 16, 0x11223344}), 12u);
    CHECK_EQ(c.call("RtlCompareMemoryUlong", {b, 12, 0x11223344}), 12u);
    CHECK_EQ(c.call("RtlCompareMemoryUlong", {b, 11, 0x11223344}), 8u);
    CHECK_EQ(c.call("RtlCompareMemoryUlong", {b, 3, 0x11223344}), 0u);
    CHECK_EQ(c.call("RtlCompareMemoryUlong", {b, 12, 0x11223345}), 0u);

    std::memcpy(c.k.ptr<char>(a), "0123456789", 10);
    c.call("RtlMoveMemory", {a + 2, a, 8});                 // over itself, both ways
    CHECK(same(a, "0101234567"));
    c.call("RtlMoveMemory", {a, a + 1, 9});
    CHECK(same(a, "1012345677"));
    c.call("RtlMoveMemory", {b, a, 10});
    CHECK_EQ(c.call("RtlCompareMemory", {a, b, 10}), 10u);
    c.byte(b + 6) = 'x';
    CHECK_EQ(c.call("RtlCompareMemory", {a, b, 10}), 6u);
    c.byte(b) = 'x';
    CHECK_EQ(c.call("RtlCompareMemory", {a, b, 10}), 0u);
    CHECK_EQ(c.call("RtlCompareMemory", {a, b, 0}), 0u);
}

static uint32_t low(int64_t v) { return uint32_t(v); }
static uint32_t high(int64_t v) { return uint32_t(uint64_t(v) >> 32); }

TEST_CASE(arithmetic) {
    Console c;
    const auto multiply = [&](int64_t a, int32_t b) { c.call("RtlExtendedIntegerMultiply", {low(a), high(a), uint32_t(b)}); return int64_t(c.wide()); };
    CHECK_EQ(multiply(100, 3), 300);
    CHECK_EQ(multiply(-5'000'000'000, 7), -35'000'000'000);
    CHECK_EQ(multiply(-5'000'000'000, -7), 35'000'000'000);
    CHECK_EQ(multiply(0x4000000000000001, 4), 4);           // what goes over is lost

    const uint32_t rest = c.memory(4);
    const auto divide = [&](int64_t a, uint32_t b) { c.call("RtlExtendedLargeIntegerDivide", {low(a), high(a), b, rest}); return c.wide(); };
    CHECK(divide(300, 8) == 37 && c.word(rest) == 4);
    CHECK(divide(-300, 8) == 0x1FFFFFFFFFFFFFDA && c.word(rest) == 4);                  // console: nothing has a sign here
    CHECK(divide(-300, 0xFFFFFFF8) == 0x100000007 && c.word(rest) == uint32_t(-244));   // console
    CHECK(divide(300, 0xFFFFFFF8) == 0 && c.word(rest) == 300);                         // console
    CHECK(c.call("RtlExtendedLargeIntegerDivide", {90, 0, 9, 0}) == 10 && c.wide() == 10);                                  // without a remainder

    uint32_t raised = 0, from = 0;
    c.bridge.on_exception = [&](X86Context&, uint32_t address, uint32_t status) { raised = status; from = address; };
    c.word(rest) = 77;
    divide(300, 0);
    CHECK(raised == 0xC0000094 && from == kBack && c.word(rest) == 77);

    // By 10000, 7 and 1000 with what a compiler of the time has for them: 2^(64 + shift) / divisor, rounded up.
    const auto magic = [&](int64_t a, uint64_t m, uint32_t shift) { c.call("RtlExtendedMagicDivide", {low(a), high(a), uint32_t(m), uint32_t(m >> 32), shift}); return int64_t(c.wide()); };
    CHECK_EQ(magic(1'234'567'890'123'456, 0xD1B71758E219652C, 13), 123'456'789'012);
    CHECK_EQ(magic(-1'234'567'890'123'456, 0xD1B71758E219652C, 13), -123'456'789'012);  // towards zero
    CHECK_EQ(magic(9999, 0xD1B71758E219652C, 13), 0);
    CHECK_EQ(magic(INT64_MIN, 0xD1B71758E219652C, 13), INT64_MIN / 10000);
    CHECK_EQ(magic(INT64_MAX, 0xD1B71758E219652C, 13), INT64_MAX / 10000);
    CHECK_EQ(magic(100, 0x8000000000000000, 0), 50);

    CHECK_EQ(c.call("RtlUlongByteSwap", {0x12345678}), 0x78563412u);
    CHECK_EQ(c.call("RtlUshortByteSwap", {0xABCD1234}) & 0xFFFF, 0x3412u);
}

TEST_CASE(masks) {
    Console c;
    const uint32_t mask = c.memory(4), mapping = c.memory(16);
    for (uint32_t n = 0; n < 4; ++n) c.word(mapping + n * 4) = 1u << n;                 // read, write, execute, all
    const auto map = [&](uint32_t m) { c.word(mask) = m; c.call("RtlMapGenericMask", {mask, mapping}); return uint32_t(c.word(mask)); };
    CHECK_EQ(map(0x80000000), 1u);
    CHECK_EQ(map(0x40000000), 2u);
    CHECK_EQ(map(0x20000000), 4u);
    CHECK_EQ(map(0x10000000), 8u);
    CHECK_EQ(map(0xF0100080), 0x0010008Fu);
    CHECK_EQ(map(0x001F0003), 0x001F0003u);
}

TEST_MAIN_BEGIN
    RUN(memory);
    RUN(arithmetic);
    RUN(masks);
TEST_MAIN_END
