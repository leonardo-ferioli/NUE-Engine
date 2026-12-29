// Counted strings of UTF-16. What is compared with a console's answers is said so (xbox_kernel_test_suite).
#include "test_core.hpp"

using namespace core_test;

static UnicodeString& at(Console& c, uint32_t string) { return *c.k.ptr<UnicodeString>(string); }
static uint32_t text(Console& c, std::u16string_view s) {                               // with a zero
    const uint32_t a = c.memory(uint32_t(s.size() + 1) * 2);
    std::memcpy(c.k.ptr<uint16_t>(a), s.data(), s.size() * 2);
    return a;
}
static uint32_t make(Console& c, std::u16string_view s, uint32_t room) {                // of bytes, filled with '#', and no zero anywhere
    const uint32_t string = c.memory(sizeof(UnicodeString)), buffer = text(c, std::u16string(room / 2 + 2, u'#'));
    std::memcpy(c.k.ptr<uint16_t>(buffer), s.data(), s.size() * 2);
    at(c, string) = {uint16_t(s.size() * 2), uint16_t(room), buffer};
    return string;
}
static bool holds(Console& c, uint32_t string, std::u16string_view s, int behind) {         // the character after the text; -1: there is no room for one
    const UnicodeString u = at(c, string);
    const uint16_t* const w = c.k.ptr<uint16_t>(u.Buffer);
    bool same = u.Length == s.size() * 2 && (behind < 0 || w[s.size()] == behind);
    for (size_t n = 0; same && n < s.size(); ++n) same = w[n] == s[n];
    if (!same) std::printf("  it has %u bytes\n", unsigned(u.Length));
    return same;
}

TEST_CASE(beginning_and_end) {
    Console c;
    const uint32_t s = c.memory(sizeof(UnicodeString)), xbox = text(c, u"Xbox");
    c.call("RtlInitUnicodeString", {s, xbox});
    CHECK(at(c, s).Length == 8 && at(c, s).MaximumLength == 10 && at(c, s).Buffer == xbox);
    c.call("RtlInitUnicodeString", {s, 0});                 // console: all zeros
    CHECK(at(c, s).Length == 0 && at(c, s).MaximumLength == 0 && at(c, s).Buffer == 0);

    CHECK_EQ(c.call("RtlCreateUnicodeString", {s, xbox}) & 0xFF, 1u);
    const uint32_t copy = at(c, s).Buffer;
    CHECK(copy != xbox && holds(c, s, u"Xbox", 0) && at(c, s).MaximumLength == 10 && c.bridge.memory().system_size(copy) >= 10);
    c.call("RtlFreeUnicodeString", {s});
    CHECK(at(c, s).Length == 0 && at(c, s).MaximumLength == 0 && at(c, s).Buffer == 0 && c.bridge.memory().system_size(copy) == 0);
    c.call("RtlFreeUnicodeString", {s});
    at(c, s) = {1, 2, 3};
    CHECK_EQ(c.call("RtlCreateUnicodeString", {s, text(c, std::u16string(0x7FFF, u'x'))}) & 0xFF, 0u);          // 65536 bytes with the zero: too long
    CHECK_EQ(at(c, s).Buffer, 3u);
    CHECK_EQ(c.call("RtlCreateUnicodeString", {s, text(c, std::u16string(0x7FFE, u'x'))}) & 0xFF, 1u);
    CHECK(at(c, s).Length == 0xFFFC && at(c, s).MaximumLength == 0xFFFE);
}

TEST_CASE(copies) {
    Console c;
    const uint32_t s = make(c, u"abcd", 8);
    uint32_t d = make(c, u"", 12);
    c.call("RtlCopyUnicodeString", {d, s});
    CHECK(holds(c, d, u"abcd", 0) && at(c, d).MaximumLength == 12);                     // a zero, because there is room
    d = make(c, u"", 8);
    c.call("RtlCopyUnicodeString", {d, s});
    CHECK(holds(c, d, u"abcd", u'#'));
    d = make(c, u"", 6);
    c.call("RtlCopyUnicodeString", {d, s});                 // console: cut off
    CHECK(holds(c, d, u"abc", u'#'));
    c.call("RtlCopyUnicodeString", {d, 0});
    CHECK(holds(c, d, u"", u'a'));
}

TEST_CASE(appends) {
    Console c;
    const uint32_t d = make(c, u"Xb", 12);
    CHECK_EQ(c.call("RtlAppendUnicodeToString", {d, text(c, u"ox")}), 0u);
    CHECK(holds(c, d, u"Xbox", 0));
    CHECK_EQ(c.call("RtlAppendUnicodeStringToString", {d, make(c, u" or", 6)}), 0xC0000023u);
    CHECK(holds(c, d, u"Xbox", 0));
    CHECK_EQ(c.call("RtlAppendUnicodeToString", {d, text(c, u" or")}), 0xC0000023u);
    CHECK_EQ(c.call("RtlAppendUnicodeStringToString", {d, make(c, u" 1", 4)}), 0u);     // to the last byte, and no zero
    CHECK(holds(c, d, u"Xbox 1", u'#'));
    CHECK_EQ(c.call("RtlAppendUnicodeToString", {d, 0}), 0u);
    CHECK_EQ(c.call("RtlAppendUnicodeToString", {d, text(c, u"")}), 0u);
    CHECK_EQ(c.call("RtlAppendUnicodeStringToString", {d, make(c, u"", 0)}), 0u);
    CHECK(holds(c, d, u"Xbox 1", u'#'));
}

TEST_CASE(compares) {
    Console c;
    const auto compare = [&](std::u16string_view a, std::u16string_view b, uint32_t ignore_case) {
        const uint32_t x = make(c, a, uint32_t(a.size()) * 2), y = make(c, b, uint32_t(b.size()) * 2);
        const int32_t distance = int32_t(c.call("RtlCompareUnicodeString", {x, y, ignore_case}));
        CHECK_EQ(c.call("RtlEqualUnicodeString", {x, y, ignore_case}) & 0xFF, distance == 0 ? 1u : 0u);
        CHECK_EQ(int32_t(c.call("RtlCompareUnicodeString", {y, x, ignore_case})), -distance);
        return distance;
    };
    CHECK_EQ(compare(u"Xbox", u"Xbox", 0), 0);
    CHECK_EQ(compare(u"Xbox", u"Xb", 0), 4);                // console: the lengths are bytes
    CHECK_EQ(compare(u"Xbox", u"Xbox Original", 0), -18);   // console
    CHECK_EQ(compare(u"xbox", u"XBOX", 0), 32);
    CHECK_EQ(compare(u"xbox", u"XBOX", 1), 0);
    CHECK_EQ(compare(u"\u043A\u03C9\u00FF", u"\u041A\u03A9\u0178", 1), 0);
    CHECK_EQ(compare(u"\u00DF", u"SS", 1), 0xDF - 'S');
    CHECK_EQ(compare(u"\uFFFF", u"\x0001", 0), 0xFFFE);
}

TEST_CASE(cases) {
    Console c;
    uint32_t d = c.memory(sizeof(UnicodeString));
    const uint32_t s = make(c, u"Xbox \u00E9\u0416\u03C2", 16);
    CHECK_EQ(c.call("RtlUpcaseUnicodeString", {d, s, 1}), 0u);
    CHECK(holds(c, d, u"XBOX \u00C9\u0416\u03C2", -1) && at(c, d).MaximumLength == 16); // console: as long as the text, with no room for a zero
    const uint32_t block = at(c, d).Buffer;
    CHECK(block != at(c, s).Buffer && c.bridge.memory().system_size(block) >= 16);
    c.call("RtlFreeUnicodeString", {d});
    CHECK_EQ(c.bridge.memory().system_size(block), 0u);
    CHECK_EQ(c.call("RtlDowncaseUnicodeString", {d, s, 1}), 0u);
    CHECK(holds(c, d, u"xbox \u00E9\u0436\u03C2", -1) && at(c, d).MaximumLength == 16);
    d = make(c, u"", 14);
    CHECK_EQ(c.call("RtlUpcaseUnicodeString", {d, s, 0}), 0x80000005u);                 // console
    CHECK_EQ(c.call("RtlDowncaseUnicodeString", {d, s, 0}), 0x80000005u);
    CHECK_EQ(c.k.ptr<uint16_t>(at(c, d).Buffer)[0], uint16_t('#'));
    d = make(c, u"", 16);
    CHECK_EQ(c.call("RtlDowncaseUnicodeString", {d, s, 0}), 0u);
    CHECK(holds(c, d, u"xbox \u00E9\u0436\u03C2", u'#'));
    CHECK_EQ(c.call("RtlUpcaseUnicodeString", {s, s, 0}), 0u);                          // into itself
    CHECK(holds(c, s, u"XBOX \u00C9\u0416\u03C2", u'#'));
}

TEST_MAIN_BEGIN
    RUN(beginning_and_end);
    RUN(copies);
    RUN(appends);
    RUN(compares);
    RUN(cases);
TEST_MAIN_END
