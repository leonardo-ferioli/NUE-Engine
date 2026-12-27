// The guest's printf: arguments from registers and stack of either calling convention, and from the two kinds of va_list.
#include "nue_legacy/ppc/format.hpp"
#include "nue_test.h"

#include <vector>

using namespace nue::legacy::ppc;

namespace {
std::vector<uint8_t> g_memory(0x4000);
uint8_t* const base = g_memory.data();

uint32_t text(uint32_t at, const char* s) { std::memcpy(base + at, s, std::strlen(s) + 1); return at; }

std::string g_said;
void say750(PPCContext750&, const char* format, VarArgs750 arguments) { g_said = format_guest(base, format, arguments); }
void say_cell(PPCContextCell&, const char* format, VarArgsCell arguments) { g_said = format_guest(base, format, arguments); }

TEST_CASE(a_750) {
    PPCContext750 c;
    std::memset(static_cast<void*>(&c), 0, sizeof c);
    c.r1.u64 = 0x3000;
    c.r3.u64 = text(0x100, "%s=%d %5.2f|%-6s|%06x %llx %c%% %u %hhd");
    c.r4.u64 = text(0x200, "speed");
    c.r5.u64 = uint32_t(-7);
    c.f1.f64 = 3.14159;
    c.r6.u64 = text(0x210, "ab");
    c.r7.u64 = 0xBEEF;
    c.r8.u64 = 0x99;                                            // not used: a doubleword starts at an odd register
    c.r9.u64 = 0x12345678;
    c.r10.u64 = 0x9ABCDEF0;
    to_be<uint32_t>(base + 0x3008, 'z');                        // the rest lies on the stack
    to_be<uint32_t>(base + 0x300C, 4000000000u);
    to_be<uint32_t>(base + 0x3010, 0x1FF);
    adapt750<&say750>(c, base);
    CHECK_STR(g_said.c_str(), "speed=-7  3.14|ab    |00beef 123456789abcdef0 z% 4000000000 -1");
}

TEST_CASE(a_cell) {
    PPCContextCell c;
    std::memset(static_cast<void*>(&c), 0, sizeof c);
    c.r1.u64 = 0x3000;
    c.r3.u64 = text(0x100, "%ld %lx %.3s %*d|%-*d| %e %s");
    c.r4.s64 = -5000000000;
    c.r5.u64 = 0x123456789Aull;
    c.r6.u64 = text(0x200, "abcdef");
    c.r7.u64 = 6;
    c.r8.u64 = 42;
    c.r9.u64 = 4;
    c.r10.u64 = 7;
    to_be<double>(base + 0x3000 + 48 + 64, 0.5);
    to_be<uint64_t>(base + 0x3000 + 48 + 72, 0);
    adapt_cell<&say_cell>(c, base);
    CHECK_STR(g_said.c_str(), "-5000000000 123456789a abc     42|7   | 5.000000e-01 (null)");
}

TEST_CASE(lists) {
    // 750: the first three integers were taken by name; r6 is next. The save area holds r3-r10, then f1-f8.
    auto* tag = reinterpret_cast<VaListTag750*>(base + 0x400);
    *tag = {};
    tag->gpr = 3;
    tag->overflow = 0x500;
    tag->registers = 0x600;
    to_be<uint32_t>(base + 0x600 + 3 * 4, 11);
    to_be<double>(base + 0x600 + 32, 2.5);
    CHECK(format_guest(base, "%i %g", VaList750(base, tag)) == "11 2.5");
    // the Cell: places of 8 bytes one after the other
    to_be<uint64_t>(base + 0x700, uint64_t(int64_t(-3)));
    to_be<double>(base + 0x708, 1.25);
    to_be<uint64_t>(base + 0x710, 0x500);
    CHECK(format_guest(base, "%d %a%n", VaListCell(base, 0x700)).starts_with("-3 0x"));
    CHECK(from_be<uint32_t>(base + 0x500) >= 5);
}

TEST_CASE(odd_ones) {
    to_be<uint64_t>(base + 0x700, 9);
    CHECK(format_guest(base, "100%", VaListCell(base, 0x700)) == "100%");
    CHECK(format_guest(base, "%y%d", VaListCell(base, 0x700)) == "%y9");
    CHECK(format_guest(base, "%.0d|%+d|%#o", VaListCell(base, 0x720)) == "|+0|0");
}
}  // namespace

TEST_MAIN_BEGIN
RUN(a_750);
RUN(a_cell);
RUN(lists);
RUN(odd_ones);
TEST_MAIN_END
