// Programs as large as real ones. The analysis goes over the code a fixed number of times: something that looked at all functions for each function would not end before
// the test is stopped (120 seconds).
#include "analyse/look.hpp"

#include <chrono>

using namespace nue::legacy::ppc;
using namespace nue::legacy::ppc::test;

namespace {
constexpr uint32_t kCode = 0x02000000, kData = 0x10000000, kWords = 50, kSwitchEvery = 8, kUnnamedEvery = 100;

void put(std::vector<uint8_t>& to, uint32_t w) { for (int s = 24; s >= 0; s -= 8) to.push_back(uint8_t(w >> s)); }
Word branch(uint32_t word, uint32_t at, uint32_t to) { return raw(word | ((to - at) & 0x03FFFFFC)); }

// `count` functions of 50 instructions without symbols. Each calls two others, so that all are reached from the first, except that nobody calls every hundredth. Every eighth
// has a switch.
Program large(uint32_t count) {
    std::vector<uint8_t> code, data;
    code.reserve(size_t(count) * kWords * 4);
    for (uint32_t f = 0; f < count; ++f) {
        const uint32_t start = kCode + f * kWords * 4;
        std::vector<Word> w = enter(Cpu::Espresso);
        const auto here = [&] { return start + uint32_t(w.size()) * 4; };
        for (const uint32_t callee : {2 * f + 1, 2 * f + 2})
            w.push_back(callee < count && callee % kUnnamedEvery != 0 ? branch(0x48000001, here(), kCode + callee * kWords * 4) : nop());
        const uint32_t end = start + (kWords - 4) * 4;
        if (f % kSwitchEvery == 0) {
            const uint32_t table = kData + uint32_t(data.size()), cases = here() + 8 * 4;
            for (const Word& x : {i(Op::cmpli, 0, 0, 3, 7), raw(0x41810000 | ((end - (here() + 4)) & 0xFFFC)), i(Op::addis, 4, 0, int((table + 0x8000) >> 16)), i(Op::rlwinm, 0, 3, 2, 0, 29),
                                  i(Op::addi, 4, 4, int(int16_t(table))), i(Op::lwzx, 0, 4, 0), mtctr(0), bctr()}) w.push_back(x);
            for (uint32_t k = 0; k < 8; ++k) {
                put(data, cases + k * 8);
                w.push_back(li(3, int(k)));
                w.push_back(branch(0x48000000, here(), end));
            }
        }
        while (w.size() < kWords - 4) w.push_back(i(Op::addi, 3, 3, 1));
        for (const Word& x : leave(Cpu::Espresso)) w.push_back(x);
        for (const Word& x : w) put(code, x.word);
    }
    Program p;
    p.name = "large";
    p.cpu = Cpu::Espresso;
    p.entry = kCode;
    p.sections.push_back({".text", kCode, uint32_t(code.size()), true, false, std::move(code)});
    p.sections.push_back({".rodata", kData, uint32_t(data.size()), false, false, std::move(data)});
    return p;
}

TEST_CASE(a_large_program) {
    constexpr uint32_t kFunctions = 40000;
    tool::Unit u;
    const Program p = large(kFunctions);
    const auto begin = std::chrono::steady_clock::now();
    const std::vector<std::string> notes = analysed(u, p);
    const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - begin).count();
    std::printf("  %u instructions in %u functions: %.1f seconds\n", kFunctions * kWords, kFunctions, seconds);
    CHECK(notes.empty());
    CHECK_EQ(u.functions.size(), size_t(kFunctions));
    CHECK_EQ(u.jump_tables.size(), size_t(kFunctions / kSwitchEvery));
    uint32_t wrong = 0;
    for (const auto& [address, f] : u.functions) if ((address - kCode) % (kWords * 4) != 0 || f.size != kWords * 4 || f.flat) ++wrong;
    CHECK_EQ(wrong, 0u);
}
// One function with a switch after the other, each reached only through the cases of the one before it.
TEST_CASE(a_long_function) {
    constexpr int kSwitches = 100;
    Listing l(Cpu::Gekko);
    l.function("f", {mr(9, 3)});
    for (int n = 0; n < kSwitches; ++n) {
        const std::string s = "s" + std::to_string(n), next = "s" + std::to_string(n + 1);
        l.block(s, {i(Op::rlwinm, 0, 9, 2, 28, 29), high(5, "t" + std::to_string(n)), low(5, 5, "t" + std::to_string(n)), i(Op::lwzx, 0, 5, 0), mtctr(0), bctr()});
        std::vector<Word> labels;
        for (int k = 0; k < 4; ++k) {
            l.block(s + "_" + std::to_string(k), {i(Op::addi, 3, 3, k), b(next)});
            labels.push_back(address(s + "_" + std::to_string(k)));
        }
        l.data("t" + std::to_string(n), labels);
    }
    l.block("s" + std::to_string(kSwitches), {blr()});
    tool::Unit u;
    CHECK(analysed(u, l.program("f", false)).empty());
    CHECK_FUNCTIONS(u, l, ({{"f", ""}}));
    CHECK_EQ(u.jump_tables.size(), size_t(kSwitches));
    for (const auto& [at, table_of] : u.jump_tables) CHECK_EQ(table_of.labels.size(), size_t(4));
    CHECK(translates(u));
}
}  // namespace

TEST_MAIN_BEGIN
RUN(a_large_program);
RUN(a_long_function);
TEST_MAIN_END
