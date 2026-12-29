// Capitals and small letters, of 8 and of 16 bits. The 8-bit answers were measured on a console by xbox_kernel_test_suite.
#include "test_core.hpp"

using namespace core_test;

TEST_CASE(bytes) {
    Console c;
    for (uint32_t n = 0; n < 256; ++n) {
        const bool small_letter = (n >= 'a' && n <= 'z') || (n >= 0xE0 && n <= 0xFE && n != 0xF7), capital = (n >= 'A' && n <= 'Z') || (n >= 0xC0 && n <= 0xDE && n != 0xD7);
        CHECK_EQ(c.call("RtlUpperChar", {n}) & 0xFF, n == 0xFF ? uint32_t('?') : small_letter ? n - 32 : n);
        CHECK_EQ(c.call("RtlLowerChar", {n}) & 0xFF, capital ? n + 32 : n);
    }
    CHECK_EQ(c.call("RtlUpperChar", {0xFFFFFF61}) & 0xFF, uint32_t('A'));               // the rest of the word is the caller's
}

TEST_CASE(pairs) {
    Console c;
    static constexpr uint16_t kPairs[][2] = {
        {'a', 'A'}, {'z', 'Z'}, {0x00E9, 0x00C9}, {0x00FF, 0x0178}, {0x0101, 0x0100}, {0x0137, 0x0136}, {0x0148, 0x0147}, {0x017E, 0x017D}, {0x01C6, 0x01C4}, {0x0259, 0x018F},
        {0x03B1, 0x0391}, {0x03C3, 0x03A3}, {0x03CE, 0x038F}, {0x0430, 0x0410}, {0x0451, 0x0401}, {0x045F, 0x040F}, {0x0491, 0x0490}, {0x0561, 0x0531}, {0x1E95, 0x1E94}, {0x1F00, 0x1F08},
        {0x1F7D, 0x1FFB}, {0x2170, 0x2160}, {0x24E9, 0x24CF}, {0xFF41, 0xFF21},
    };
    for (const auto& p : kPairs) {
        CHECK_EQ(c.call("RtlUpcaseUnicodeChar", {p[0]}), uint32_t(p[1]));
        CHECK_EQ(c.call("RtlUpcaseUnicodeChar", {p[1]}), uint32_t(p[1]));
        CHECK_EQ(c.call("RtlDowncaseUnicodeChar", {p[1]}), uint32_t(p[0]));
        CHECK_EQ(c.call("RtlDowncaseUnicodeChar", {p[0]}), uint32_t(p[0]));
    }
    // Without a partner, or with one that the kernel does not take: signs, the sharp s, micro, the dotless i, the long s, the final sigma, the middle one of three.
    for (const uint32_t alone : {0x40u, 0x5Bu, 0x60u, 0x7Bu, 0xD7u, 0xF7u, 0xDFu, 0xB5u, 0x0131u, 0x017Fu, 0x03C2u, 0x01C5u, 0x0138u, 0x0149u, 0x4E00u, 0xAC00u, 0xD800u, 0xFFFFu}) {
        CHECK_EQ(c.call("RtlUpcaseUnicodeChar", {alone}), alone);
        CHECK_EQ(c.call("RtlDowncaseUnicodeChar", {alone}), alone);
    }
    // Pairs of a later Unicode than the console's.
    for (const uint32_t younger : {0x0219u, 0x0180u, 0x0450u, 0x0371u, 0x2C61u, 0xA641u, 0x03D9u}) CHECK_EQ(c.call("RtlUpcaseUnicodeChar", {younger}), younger);
}

// The whole table at once: how many characters change, a sum over all of them, and the way back.
TEST_CASE(whole_table) {
    Console c;
    const auto sum_of = [&](const char* function, uint32_t& changed) {
        uint32_t sum = 0x811C9DC5;                          // FNV-1a
        changed = 0;
        for (uint32_t n = 0; n < 0x10000; ++n) {
            const uint32_t v = c.call(function, {n});
            changed += v != n;
            sum = (sum ^ (v & 0xFF)) * 16777619u;
            sum = (sum ^ (v >> 8)) * 16777619u;
        }
        return sum;
    };
    uint32_t changed = 0;
    CHECK_EQ(sum_of("RtlUpcaseUnicodeChar", changed), 0x9B4F6C50u);
    CHECK_EQ(changed, 662u);
    CHECK_EQ(sum_of("RtlDowncaseUnicodeChar", changed), 0x41E195FCu);
    CHECK_EQ(changed, 662u);
    for (uint32_t n = 0; n < 0x10000; ++n) {
        const uint32_t up = c.call("RtlUpcaseUnicodeChar", {n});
        if (up != n) CHECK_EQ(c.call("RtlDowncaseUnicodeChar", {up}), n);
    }
}

TEST_MAIN_BEGIN
    RUN(bytes);
    RUN(pairs);
    RUN(whole_table);
TEST_MAIN_END
