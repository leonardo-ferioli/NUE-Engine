// Between 8-bit characters and UTF-16, and between numbers and text. "console" marks an answer that was measured on one (xbox_kernel_test_suite); the numbers' answers were
// compared with those of the Windows kernel's library.
#include "test_core.hpp"

using namespace core_test;

static uint32_t text(Console& c, std::u16string_view s) {
    const uint32_t a = c.memory(uint32_t(s.size() + 1) * 2);
    std::memcpy(c.k.ptr<uint16_t>(a), s.data(), s.size() * 2);
    return a;
}
static uint32_t unicode(Console& c, uint32_t bytes, uint32_t room, uint32_t buffer) {
    const uint32_t s = c.memory(sizeof(UnicodeString));
    *c.k.ptr<UnicodeString>(s) = {uint16_t(bytes), uint16_t(room), buffer};
    return s;
}
static AnsiString& narrow(Console& c, uint32_t s) { return *c.k.ptr<AnsiString>(s); }
static UnicodeString& wide(Console& c, uint32_t s) { return *c.k.ptr<UnicodeString>(s); }

TEST_CASE(to_unicode) {
    Console c;
    const uint32_t s = c.ansi("Xbox\x80\xE9\xFF"), d = unicode(c, 0, 0, 0);
    CHECK_EQ(c.call("RtlAnsiStringToUnicodeString", {d, s, 1}), 0u);
    const uint32_t block = wide(c, d).Buffer;
    CHECK(wide(c, d).Length == 14 && wide(c, d).MaximumLength == 16 && c.bridge.memory().system_size(block) >= 16);
    static constexpr uint16_t kExpected[] = {'X', 'b', 'o', 'x', 0x80, 0xE9, 0xFF, 0};          // the same numbers: 0x80 is not the euro sign
    CHECK(std::memcmp(c.k.ptr<uint16_t>(block), kExpected, sizeof kExpected) == 0);
    c.call("RtlFreeUnicodeString", {d});
    CHECK_EQ(c.bridge.memory().system_size(block), 0u);

    const uint32_t buffer = c.memory(32), t = unicode(c, 0, 15, buffer);
    c.word(buffer) = 0x23232323;
    CHECK_EQ(c.call("RtlAnsiStringToUnicodeString", {t, s, 0}), 0x80000005u);           // console: one byte too few for the zero
    CHECK_EQ(c.word(buffer), 0x23232323u);
    wide(c, t).MaximumLength = 16;
    CHECK_EQ(c.call("RtlAnsiStringToUnicodeString", {t, s, 0}), 0u);
    CHECK(wide(c, t).Length == 14 && std::memcmp(c.k.ptr<uint16_t>(buffer), kExpected, sizeof kExpected) == 0);
    const uint32_t empty = c.ansi("");
    CHECK_EQ(c.call("RtlAnsiStringToUnicodeString", {unicode(c, 0, 0, buffer), empty, 0}), 0x80000005u);        // console: the zero needs room as well
    narrow(c, empty) = {0x7FFF, 0x7FFF, c.memory(0x8000)};
    CHECK_EQ(c.call("RtlAnsiStringToUnicodeString", {d, empty, 1}), 0xC00000F0u);       // console
}

TEST_CASE(to_ansi) {
    Console c;
    const uint32_t source = text(c, u"Xbox\u0100\uFFFF\u00FF"), s = unicode(c, 14, 16, source), d = c.memory(sizeof(AnsiString));
    CHECK_EQ(c.call("RtlUnicodeStringToAnsiString", {d, s, 1}), 0u);
    const uint32_t block = narrow(c, d).Buffer;
    CHECK(narrow(c, d).Length == 7 && narrow(c, d).MaximumLength == 8);
    CHECK_STR(c.k.ptr<char>(block), "Xbox??\xFF");                                      // console, but for the last one
    c.call("RtlFreeAnsiString", {d});
    CHECK_EQ(c.bridge.memory().system_size(block), 0u);

    const uint32_t buffer = c.memory(16);
    narrow(c, d) = {0, 8, buffer};
    CHECK_EQ(c.call("RtlUnicodeStringToAnsiString", {d, s, 0}), 0u);
    CHECK(narrow(c, d).Length == 7 && std::strcmp(c.k.ptr<char>(buffer), "Xbox??\xFF") == 0);
    std::memset(c.k.ptr<char>(buffer), '#', 16);
    narrow(c, d) = {0, 5, buffer};
    CHECK_EQ(c.call("RtlUnicodeStringToAnsiString", {d, s, 0}), 0x80000005u);           // console: what fits is there, with its zero
    CHECK(narrow(c, d).Length == 4 && narrow(c, d).MaximumLength == 5 && std::memcmp(c.k.ptr<char>(buffer), "Xbox\0#", 6) == 0);
    narrow(c, d) = {3, 0, buffer};
    std::memset(c.k.ptr<char>(buffer), '#', 16);
    CHECK_EQ(c.call("RtlUnicodeStringToAnsiString", {d, s, 0}), 0x80000005u);           // console: no room at all, nothing written
    CHECK_EQ(c.word(buffer), 0x23232323u);
}

TEST_CASE(without_strings) {
    Console c;
    const uint32_t bytes = c.string("ab\xE9z"), out = c.memory(32), size = c.memory(4);
    const auto wipe = [&] { std::memset(c.k.ptr<char>(out), '#', 32); };
    wipe();
    CHECK_EQ(c.call("RtlMultiByteToUnicodeN", {out, 7, size, bytes, 4}), 0u);           // three fit
    CHECK(c.word(size) == 6 && std::memcmp(c.k.ptr<char>(out), "a\0b\0\xE9\0##", 8) == 0);
    CHECK_EQ(c.call("RtlMultiByteToUnicodeN", {out, 32, 0, bytes, 4}), 0u);             // who does not ask is not told
    CHECK(std::memcmp(c.k.ptr<char>(out), "a\0b\0\xE9\0z\0##", 10) == 0);

    const uint32_t units = text(c, u"a\u00E9\u0436\u00FFz");
    wipe();
    CHECK_EQ(c.call("RtlUnicodeToMultiByteN", {out, 32, size, units, 10}), 0u);
    CHECK(c.word(size) == 5 && std::memcmp(c.k.ptr<char>(out), "a\xE9?\xFFz#", 6) == 0);
    wipe();
    CHECK_EQ(c.call("RtlUpcaseUnicodeToMultiByteN", {out, 32, size, units, 10}), 0u);
    CHECK(c.word(size) == 5 && std::memcmp(c.k.ptr<char>(out), "A\xC9??Z#", 6) == 0);
    wipe();
    CHECK_EQ(c.call("RtlUpcaseUnicodeToMultiByteN", {out, 2, 0, units, 10}), 0u);
    CHECK(std::memcmp(c.k.ptr<char>(out), "A\xC9#", 3) == 0);
    wipe();
    CHECK_EQ(c.call("RtlUnicodeToMultiByteN", {out, 1, size, units, 10}), 0u);
    CHECK(c.word(size) == 1 && std::memcmp(c.k.ptr<char>(out), "a#", 2) == 0);

    CHECK_EQ(c.call("RtlMultiByteToUnicodeSize", {size, bytes, 4}), 0u);
    CHECK_EQ(c.word(size), 8u);
    CHECK_EQ(c.call("RtlUnicodeToMultiByteSize", {size, units, 10}), 0u);
    CHECK_EQ(c.word(size), 5u);
}

TEST_CASE(reads_numbers) {
    struct Case { const char* text; uint32_t base, status, value; };
    static constexpr Case kCases[] = {
        {"", 0, 0, 0}, {"  -12", 0, 0, 0xFFFFFFF4}, {"0x1Fz", 0, 0, 0x1F}, {"0X1F", 0, 0, 0}, {"0b101", 0, 0, 5}, {"0o17", 0, 0, 15}, {"017", 0, 0, 17}, {"-0x10", 0, 0, 0xFFFFFFF0},
        {"+7", 10, 0, 7}, {"- 7", 10, 0, 0}, {"\t\n 7", 0, 0, 7}, {"99999999999", 10, 0, 0x4876E7FF}, {"0x12", 16, 0, 0}, {"fFg", 16, 0, 255}, {"1012", 2, 0, 5}, {"778", 8, 0, 63},
        {"zz", 0, 0, 0}, {"12", 3, 0xC000000D, 0xAAAA}, {"12", 36, 0xC000000D, 0xAAAA},
    };
    Console c;
    const uint32_t value = c.memory(4);
    for (const Case& x : kCases) {
        c.word(value) = 0xAAAA;
        CHECK_EQ(c.call("RtlCharToInteger", {c.string(x.text), x.base, value}), x.status);
        CHECK_EQ(c.word(value), x.value);
        if (!*x.text) continue;
        const std::string s = x.text;
        const uint32_t bytes = uint32_t(s.size()) * 2, u = unicode(c, bytes, bytes, text(c, std::u16string(s.begin(), s.end()) + u"5"));            // a digit after its end
        c.word(value) = 0xAAAA;
        CHECK_EQ(c.call("RtlUnicodeStringToInteger", {u, x.base, value}), x.status);
        CHECK_EQ(c.word(value), x.value);
    }
    CHECK_EQ(c.call("RtlCharToInteger", {c.string("5"), 10, 0}), 0xC0000005u);          // console
    CHECK_EQ(c.call("RtlCharToInteger", {c.string("5"), 5, 0}), 0xC000000Du);           // console: the base is looked at first
    CHECK_EQ(c.call("RtlUnicodeStringToInteger", {unicode(c, 0, 0, 0), 0, value}), 0xC000000Du);
    CHECK_EQ(c.word(value), 0u);
}

TEST_CASE(writes_numbers) {
    struct Case { uint32_t value, base; int32_t room; uint32_t status; const char* text; uint32_t compared; };            // compared: with the zero, or with what was there before
    static constexpr Case kCases[] = {
        {0, 0, 20, 0, "0\0#", 3}, {255, 16, 20, 0, "FF\0#", 4}, {255, 16, 2, 0, "FF##", 4}, {255, 16, 1, 0x80000005, "####", 4}, {255, 10, -8, 0, "00000255#", 9},
        {255, 2, -12, 0, "000011111111#", 13}, {0xFFFFFFFF, 2, 32, 0, "11111111111111111111111111111111#", 33}, {0xFFFFFFFF, 2, 33, 0, "11111111111111111111111111111111\0#", 34},
        {10, 8, 3, 0, "12\0#", 4}, {0xFFFFFFFF, 10, 20, 0, "4294967295\0#", 12}, {7, 10, 0, 0x80000005, "##", 2}, {255, 16, -1, 0x80000005, "##", 2}, {5, 3, 10, 0xC000000D, "##", 2},
    };
    Console c;
    const uint32_t out = c.memory(64);
    for (const Case& x : kCases) {
        std::memset(c.k.ptr<char>(out), '#', 64);
        CHECK_EQ(c.call("RtlIntegerToChar", {x.value, x.base, uint32_t(x.room), out}), x.status);
        CHECK(std::memcmp(c.k.ptr<char>(out), x.text, x.compared) == 0);
    }
    CHECK_EQ(c.call("RtlIntegerToChar", {5, 10, 3, 0}), 0xC0000005u);

    const uint32_t s = unicode(c, 0, 6, out);
    CHECK_EQ(c.call("RtlIntegerToUnicodeString", {0xAB, 16, s}), 0u);
    CHECK(wide(c, s).Length == 4 && wide(c, s).MaximumLength == 6 && std::memcmp(c.k.ptr<char>(out), "A\0B\0\0", 6) == 0);
    CHECK_EQ(c.call("RtlIntegerToUnicodeString", {123, 0, s}), 0x80000005u);            // three digits and the zero are 8 bytes
    CHECK_EQ(c.call("RtlIntegerToUnicodeString", {1, 7, s}), 0xC000000Du);
    wide(c, s).MaximumLength = 64;
    CHECK_EQ(c.call("RtlIntegerToUnicodeString", {0, 0, s}), 0u);
    CHECK(wide(c, s).Length == 2 && c.word(out) == '0');
}

TEST_MAIN_BEGIN
    RUN(to_unicode);
    RUN(to_ansi);
    RUN(without_strings);
    RUN(reads_numbers);
    RUN(writes_numbers);
TEST_MAIN_END
