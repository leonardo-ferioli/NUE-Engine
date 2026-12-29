// Counted strings of 8-bit characters. What is compared with a console's answers is said so: they are those that xbox_kernel_test_suite was written from.
#include "test_core.hpp"

using namespace core_test;

static AnsiString& at(Console& c, uint32_t string) { return *c.k.ptr<AnsiString>(string); }
static uint32_t make(Console& c, std::string_view text, uint16_t room) {                // room filled with '#', and no zero anywhere
    const uint32_t s = c.memory(sizeof(AnsiString)), buffer = c.memory(room + 4u);
    std::memset(c.k.ptr<char>(buffer), '#', room + 4u);
    std::memcpy(c.k.ptr<char>(buffer), text.data(), text.size());
    at(c, s) = {uint16_t(text.size()), room, buffer};
    return s;
}
static bool holds(Console& c, uint32_t string, std::string_view text, std::string_view behind) {
    const AnsiString s = at(c, string);
    const std::string_view all(c.k.ptr<char>(s.Buffer), text.size() + behind.size());
    const bool same = s.Length == text.size() && all.substr(0, text.size()) == text && all.substr(text.size()) == behind;
    if (!same) std::printf("  it is %u \"%s\"\n", unsigned(s.Length), std::string(all).c_str());
    return same;
}

TEST_CASE(beginning_and_end) {
    Console c;
    const uint32_t s = c.memory(sizeof(AnsiString)), text = c.string("Xbox");
    c.call("RtlInitAnsiString", {s, text});
    CHECK(at(c, s).Length == 4 && at(c, s).MaximumLength == 5 && at(c, s).Buffer == text);
    c.call("RtlInitAnsiString", {s, c.string("")});
    CHECK(at(c, s).Length == 0 && at(c, s).MaximumLength == 1);
    c.call("RtlInitAnsiString", {s, 0});                    // console: all zeros
    CHECK(at(c, s).Length == 0 && at(c, s).MaximumLength == 0 && at(c, s).Buffer == 0);
    c.call("RtlInitAnsiString", {s, c.string(std::string(0x10003, 'x'))});              // 16 bits are kept
    CHECK(at(c, s).Length == 3 && at(c, s).MaximumLength == 4);

    const uint32_t block = c.call("ExAllocatePool", {32});
    at(c, s) = {3, 32, block};
    c.call("RtlFreeAnsiString", {s});
    CHECK(at(c, s).Length == 0 && at(c, s).MaximumLength == 0 && at(c, s).Buffer == 0 && c.bridge.memory().system_size(block) == 0);
    c.call("RtlFreeAnsiString", {s});                       // one that has nothing
    CHECK_EQ(at(c, s).Buffer, 0u);
}

TEST_CASE(copies) {
    Console c;
    const uint32_t s = make(c, "abcdef", 6);
    uint32_t d = make(c, "", 8);
    c.call("RtlCopyString", {d, s});
    CHECK(holds(c, d, "abcdef", "####") && at(c, d).MaximumLength == 8);                // no zero is written
    d = make(c, "xyz", 4);
    c.call("RtlCopyString", {d, s});                        // console: cut off
    CHECK(holds(c, d, "abcd", "##"));
    c.call("RtlCopyString", {d, 0});
    CHECK(holds(c, d, "", "abcd") && at(c, d).MaximumLength == 4);

    d = make(c, "", 8);
    c.call("RtlUpperString", {d, make(c, "Caf\xE9 \xFF\xDF!", 8)});
    CHECK(holds(c, d, "CAF\xC9 ?\xDF!", "#"));
    d = make(c, "", 3);
    c.call("RtlUpperString", {d, s});
    CHECK(holds(c, d, "ABC", "##"));
    c.call("RtlUpperString", {s, s});
    CHECK(holds(c, s, "ABCDEF", "##"));
}

TEST_CASE(appends) {
    Console c;
    const uint32_t d = make(c, "Xbox", 8);
    CHECK_EQ(c.call("RtlAppendStringToString", {d, make(c, " or", 3)}), 0u);
    CHECK(holds(c, d, "Xbox or", "##"));                    // console: no zero
    CHECK_EQ(c.call("RtlAppendStringToString", {d, make(c, "ig", 2)}), 0xC0000023u);    // one too many: nothing of it
    CHECK(holds(c, d, "Xbox or", "##"));
    CHECK_EQ(c.call("RtlAppendStringToString", {d, make(c, "!", 1)}), 0u);
    CHECK(holds(c, d, "Xbox or!", "##"));
    CHECK_EQ(c.call("RtlAppendStringToString", {d, make(c, "", 0)}), 0u);
    CHECK(holds(c, d, "Xbox or!", "##"));
}

TEST_CASE(compares) {
    Console c;
    const auto compare = [&](std::string_view a, std::string_view b, uint32_t ignore_case) {
        const uint32_t x = make(c, a, uint16_t(a.size())), y = make(c, b, uint16_t(b.size()));
        const int32_t distance = int32_t(c.call("RtlCompareString", {x, y, ignore_case}));
        CHECK_EQ(c.call("RtlEqualString", {x, y, ignore_case}) & 0xFF, distance == 0 ? 1u : 0u);
        CHECK_EQ(int32_t(c.call("RtlCompareString", {y, x, ignore_case})), -distance);
        return distance;
    };
    CHECK_EQ(compare("Xbox", "Xbox", 0), 0);
    CHECK_EQ(compare("test", "Test", 0), 32);               // console: the distance of the characters
    CHECK_EQ(compare("test", "TEST", 1), 0);
    CHECK_EQ(compare("test_string", "this is", 1), -3);     // console: 'E' - 'H'
    CHECK_EQ(compare("Xbox", "Xb", 0), 2);                  // then that of the lengths
    CHECK_EQ(compare("a\xE9", "a\x01", 0), 0xE8);           // without a sign
    CHECK_EQ(compare("\xE9", "\xC9", 1), 0);
    CHECK_EQ(compare("_", "a", 1), 0x5F - 0x41);            // capitals are compared
    CHECK_EQ(compare("", "", 0), 0);
}

TEST_MAIN_BEGIN
    RUN(beginning_and_end);
    RUN(copies);
    RUN(appends);
    RUN(compares);
TEST_MAIN_END
