// The sprintf family. The expected texts are what Microsoft's old C library (msvcrt) writes for the same arguments.
#include "test_core.hpp"

#include <limits>

using namespace core_test;

struct Printer {
    Console c;
    uint32_t out = c.memory(1024), words = c.memory(256), room = 1024;
    std::string text(uint32_t length) { return std::string(c.k.ptr<char>(out), length); }
    // Through the function that takes a va_list: the words are the arguments as they lie on a stack.
    std::string operator()(const char* format, std::initializer_list<uint32_t> arguments) {
        uint32_t at = words;
        for (const uint32_t a : arguments) { c.word(at) = a; at += 4; }
        std::memset(c.k.ptr<char>(out), '~', room);
        const uint32_t length = c.call("RtlVsprintf", {out, c.string(format), words});
        CHECK_EQ(c.byte(out + length), 0u);
        return text(length);
    }
    std::string fraction(const char* format, double value) {
        uint32_t w[2];
        std::memcpy(w, &value, 8);
        return (*this)(format, {w[0], w[1]});
    }
};
static bool same(const std::string& a, const char* b) {
    if (a != b) std::printf("  it is \"%s\"\n  not   \"%s\"\n", a.c_str(), b);
    return a == b;
}

TEST_CASE(whole_numbers) {
    Printer p;
    const uint32_t minus_42 = uint32_t(-42);
    CHECK(same(p("%d %i %u", {uint32_t(-3), 9, 0xFFFFFFFF}), "-3 9 4294967295"));
    CHECK(same(p("%5d|%-5d|%05d|%-05d|", {42, 42, minus_42, 42}), "   42|42   |-0042|42   |"));
    CHECK(same(p("%+d|% d|%+d|%+u", {5, 5, minus_42, 9}), "+5| 5|-42|9"));
    CHECK(same(p("%.5d|%08.5d|%.0d|%.0d|", {minus_42, minus_42, 0, 7}), "-00042|  -00042||7|"));
    CHECK(same(p("%x %X %#x %#X %#x", {0xBEEF, 0xBEEF, 255, 255, 0}), "beef BEEF 0xff 0XFF 0"));
    CHECK(same(p("%#08x|%-#8x|%#8x|", {255, 255, 255}), "0x0000ff|0xff    |    0xff|"));
    CHECK(same(p("%o %#o %#o %#.3o", {8, 8, 0, 8}), "10 010 0 010"));
    CHECK(same(p("%hd %hu %hx %hd", {0x18000, 0x18000, 0xFFFF8001, 5}), "-32768 32768 8001 5"));
    CHECK(same(p("%I64d %I64x %lld %I64u", {uint32_t(-5), 0xFFFFFFFF, 0x89ABCDEF, 0x01234567, 0, 0x80000000, 0xFFFFFFFF, 0xFFFFFFFF}),
               "-5 123456789abcdef -9223372036854775808 18446744073709551615"));
    CHECK(same(p("%I32d %ld %lu", {uint32_t(-5), uint32_t(-6), 7}), "-5 -6 7"));
    CHECK(same(p("%d", {0x80000000}), "-2147483648"));
    CHECK(same(p("%p|%10p|", {0xBEEF, 0xBEEF}), "0000BEEF|  0000BEEF|"));
    CHECK(same(p("%*d|%-*d|%*d|%.*d|%.*d", {5, 42, 5, 42, uint32_t(-5), 42, 4, 42, uint32_t(-1), 42}), "   42|42   |42   |0042|42"));
    CHECK(same(p("100%% %y %-5y| %", {}), "100% y y| "));
    const uint32_t count = p.c.memory(8);
    p.c.word(count + 4) = 0xFFFFFFFF;
    CHECK(same(p("abc%n%d%hn", {count, 10, count + 4}), "abc10"));
    CHECK(p.c.word(count) == 3 && p.c.word(count + 4) == 0xFFFF0005);
}

TEST_CASE(texts) {
    Printer p;
    Console& c = p.c;
    const uint32_t abc = c.string("abc"), wide = c.memory(16);
    static constexpr uint16_t kWide[] = {'w', 0xE9, 0x416, 'x', 0};
    std::memcpy(c.k.ptr<uint16_t>(wide), kWide, sizeof kWide);
    CHECK(same(p("%s|%5s|%-5s|%05s|%.2s|%5.2s|%.0s|", {abc, abc, abc, abc, abc, abc, abc}), "abc|  abc|abc  |00abc|ab|   ab||"));
    CHECK(same(p("%s|%.3s|%8s|", {0, 0, 0}), "(null)|(nu|  (null)|"));
    CHECK(same(p("%S|%ls|%ws|%.2S|%hS|%hs|", {wide, wide, wide, wide, abc, abc}), "w\xE9?x|w\xE9?x|w\xE9?x|w\xE9|abc|abc|"));
    CHECK(same(p("%c%c|%3c|%-3c|%03c|%C|%lc|%hc", {'o', 0x1234, 'A', 'A', 'A', 0x416, 0xE9, 'z'}), "o4|  A|A  |00A|?|\xE9|z"));
    c.word(abc) = 0x23232323;                               // "####" without a zero behind it for as long as the precision says
    CHECK(same(p("%.4s", {abc}), "####"));
    const uint32_t counted = c.ansi("counted"), counted_wide = c.memory(8), empty = c.memory(8);
    c.k.ptr<AnsiString>(counted)->Length = 5;
    *c.k.ptr<UnicodeString>(counted_wide) = {8, 10, wide};
    CHECK(same(p("%Z|%10Z|%-7Z|%.2Z|%wZ|", {counted, counted, counted, counted, counted_wide}), "count|     count|count  |count|w\xE9?x|"));
    CHECK(same(p("%Z|%Z|", {0, empty}), "(null)|(null)|"));
    const std::string nul = p("a%cb", {0});
    CHECK(nul.size() == 3 && nul[1] == 0 && nul[2] == 'b');
}

TEST_CASE(fractions) {
    Printer p;
    struct Case { const char* format; double value; const char* text; };
    static const double kInf = std::numeric_limits<double>::infinity();
    static const Case kCases[] = {
        {"%f", 1.5, "1.500000"}, {"%f", 0.0, "0.000000"}, {"%f", -0.0, "-0.000000"}, {"%f", 1e-5, "0.000010"}, {"%f", 123456789.0, "123456789.000000"},
        {"%.0f", 0.5, "1"}, {"%.0f", 2.5, "3"}, {"%.0f", -2.5, "-3"}, {"%#.0f", 1.5, "2."}, {"%.2f", 0.125, "0.13"}, {"%.2f", 99.995, "100.00"}, {"%.1f", 0.05, "0.1"}, {"%.1f", 0.04, "0.0"},
        {"%.0f", 1e22, "10000000000000000000000"}, {"%.2f", 1e-30, "0.00"}, {"%.20f", 0.1, "0.10000000000000001000"},
        {"%10.3f|", -2.5, "    -2.500|"}, {"%-10.3f|", -2.5, "-2.500    |"}, {"%010.3f|", -2.5, "-00002.500|"}, {"%+.2f", 0.5, "+0.50"}, {"% .2f", 0.5, " 0.50"},
        {"%e", 123456789.0, "1.234568e+008"}, {"%e", 0.0, "0.000000e+000"}, {"%E", 1e-5, "1.000000E-005"}, {"%.0e", 2.5, "3e+000"}, {"%#.0e", 2.5, "3.e+000"}, {"%.2e", 9.995e99, "1.00e+100"},
        {"%g", 1.5, "1.5"}, {"%g", 0.0, "0"}, {"%g", 100000.0, "100000"}, {"%g", 1e6, "1e+006"}, {"%g", 999999.5, "1e+006"}, {"%g", 1e-4, "0.0001"}, {"%g", 1e-5, "1e-005"}, {"%G", 1e100, "1E+100"},
        {"%#g", 1.5, "1.50000"}, {"%#g", 0.0, "0.000000"}, {"%.3g", 1234.5, "1.23e+003"}, {"%.10g", 1234.5, "1234.5"}, {"%.0g", 0.15, "0.1"},
        {"%f", kInf, "1.#INF00"}, {"%f", -kInf, "-1.#INF00"}, {"%.2f", kInf, "1.#J"}, {"%.1f", kInf, "1.$"}, {"%.0f", kInf, "1"}, {"%e", kInf, "1.#INF00e+000"}, {"%g", kInf, "1.#INF"},
        {"%.3g", kInf, "1.#J"},
        {"%010.3f|", kInf, "000001.#IO|"}, {"%.8f", kInf, "1.#INF0000"},
    };
    for (const Case& x : kCases) CHECK(same(p.fraction(x.format, x.value), x.text));
    CHECK(same(p("%f", {0, 0xFFF80000}), "-1.#IND00"));     // as the title's processor makes one
    CHECK(same(p("%.2f", {0, 0xFFF80000}), "-1.#J"));
    CHECK(same(p("%f", {1, 0x7FF80000}), "1.#QNAN0"));
    CHECK(same(p("%g", {1, 0x7FF00000}), "1.#SNAN"));
    CHECK(same(p("%f|%d|%.1f", {0, 0x3FF80000, 7, 0, 0x40040000}), "1.500000|7|2.5"));  // eight bytes each, four for the one between them
}

TEST_CASE(room) {
    Printer p;
    Console& c = p.c;
    const uint32_t f = c.string("%s-%d"), abc = c.string("abc");
    const auto fresh = [&] { std::memset(c.k.ptr<char>(p.out), '~', 16); };
    fresh();
    CHECK_EQ(c.call("RtlSprintf", {p.out, f, abc, 12}), 6u);
    CHECK(std::memcmp(c.k.ptr<char>(p.out), "abc-12\0~", 8) == 0);
    fresh();
    CHECK_EQ(c.call("RtlSnprintf", {p.out, 7, f, abc, 12}), 6u);
    CHECK(std::memcmp(c.k.ptr<char>(p.out), "abc-12\0~", 8) == 0);
    fresh();
    CHECK_EQ(c.call("RtlSnprintf", {p.out, 6, f, abc, 12}), 6u);                        // it fits, but not its zero
    CHECK(std::memcmp(c.k.ptr<char>(p.out), "abc-12~", 7) == 0);
    fresh();
    CHECK_EQ(c.call("RtlSnprintf", {p.out, 5, f, abc, 12}), 0xFFFFFFFFu);
    CHECK(std::memcmp(c.k.ptr<char>(p.out), "abc-1~", 6) == 0);
    CHECK_EQ(c.call("RtlSnprintf", {0, 0, f, abc, 12}), 0xFFFFFFFFu);
    CHECK_EQ(c.call("RtlSnprintf", {0, 0, c.string("")}), 0u);
    c.word(p.words) = abc;
    c.word(p.words + 4) = 345;
    fresh();
    CHECK_EQ(c.call("RtlVsnprintf", {p.out, 4, f, p.words}), 0xFFFFFFFFu);
    CHECK(std::memcmp(c.k.ptr<char>(p.out), "abc-~", 5) == 0);
    CHECK_EQ(c.call("RtlVsnprintf", {p.out, 16, f, p.words}), 7u);
    CHECK_STR(c.k.ptr<char>(p.out), "abc-345");
    CHECK_EQ(c.call("RtlSprintf", {p.out, c.string("%s!"), p.out}), 8u);                // an argument where the result goes
    CHECK_STR(c.k.ptr<char>(p.out), "abc-345!");
}

TEST_MAIN_BEGIN
    RUN(whole_numbers);
    RUN(texts);
    RUN(fractions);
    RUN(room);
TEST_MAIN_END
