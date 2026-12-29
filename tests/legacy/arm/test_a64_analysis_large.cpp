// A module of the size of a real one: 40,000 functions, 16 MB of code, with frames, loops, switches, tail calls, literals, functions that never return and methods that only
// a table names. The analysis is told the first of them. It has to find all, and in a time that a person waits for.
#include "a64/switches/analysis.hpp"

#include <chrono>

using namespace a64_test;

namespace {

constexpr uint32_t kFunctions = 40000, kWords = 100;                        // words of straight code in each
std::string name(uint32_t n) { return "f" + std::to_string(n); }
bool by_pointer(uint32_t n) { return n % 50 == 49; }
uint32_t g_switches = 0;

void function(Guest& g, uint32_t n) {
    const std::string f = name(n);
    g.label(f);
    g.stp_pre(29, 30, 31, -48);
    g.add(29, 31, 0);
    g.stp(19, 20, 31, 16);
    g.mov(19, 0);
    g.movz(20, 0);
    g.label(f + ".loop");
    g.ldr(8, 19);
    for (uint32_t k = 0; k < kWords; ++k) switch ((n + k) % 5) {
        case 0: g.add_reg(20, 20, 8); break;
        case 1: g.str(20, 31, 32); break;
        case 2: g.sub(9, 8, k); break;
        case 3: g.csel(8, 8, 9, k % 14); break;
        default: g.ldr(9, 31, 32); break;
    }
    g.subs(19, 19, 8);
    g.b_cond(f + ".loop", NE);
    for (const uint32_t child : {2 * n + 1, 2 * n + 2}) if (child < kFunctions && !by_pointer(child)) g.bl(name(child));
    if (n % 7 == 0) {
        g.cmp_w(20, 3);
        g.b_cond(f + ".end", HI);
        g.adr(9, f + ".table");
        g.ldrb_w(8, 9, 20);
        g.adr(10, f + ".0");
        g.add_lsl(10, 10, 8, 2);
        g.br(10);
        g.table_here(f + ".table", 1, 2, f + ".0", {f + ".0", f + ".1", f + ".2", f + ".3"});
        for (uint32_t k = 0; k < 4; ++k) { g.label(f + "." + std::to_string(k)); g.add(0, 0, k + 1); g.b(f + ".end"); }
        g.label(f + ".end");
        ++g_switches;
    }
    if (n % 13 == 0) { g.cbnz(0, f + ".fine"); g.bl("fail"); g.word(0xFFFFFFFF); g.label(f + ".fine"); }                 // nobody comes back from there
    g.ldp(19, 20, 31, 16);
    g.ldp_post(29, 30, 31, 48);
    if (n % 11 == 0 && n + 1 < kFunctions && !by_pointer(n + 1)) g.b(name(n + 1));         // else nothing would say that a function begins there
    else g.ret();
    g.align(16);
}

}  // namespace

TEST_CASE(all_of_them) {
    Guest g;
    std::vector<std::string> methods;
    for (uint32_t n = 0; n < kFunctions; ++n) {
        function(g, n);
        if (by_pointer(n) && n % 100 != 99) methods.push_back(name(n));     // the others are for the gaps
    }
    g.label("fail");
    g.bl("fail");
    g.brk();
    Program p = g.program({{name(0), ""}});
    // The code is longer than where the builder puts its tables.
    for (size_t k = 0; k < methods.size(); ++k) p.pointers.push_back({0x40000000 + k * 8, g.offset(methods[k])});
    const auto start = std::chrono::steady_clock::now();
    const Found r = analysed(p);
    const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
    std::printf("  %.2f s for %zu functions in %zu bytes\n", seconds, r.analysis.functions.size(), p.segments[0].bytes.size());
    for (size_t k = 0; k < std::min<size_t>(r.unit.notes.size(), 6); ++k) std::printf("  %s\n", r.unit.notes[k].c_str());
    for (size_t k = 0; k < std::min<size_t>(r.unit.problems.size(), 6); ++k) std::printf("  %s\n", r.unit.problems[k].c_str());
    CHECK(r.unit.problems.empty());
    Set expected{g.offset("fail")};
    for (uint32_t n = 0; n < kFunctions; ++n) expected.insert(g.offset(name(n)));
    const Set found = r.starts();
    CHECK_EQ(found.size(), expected.size());
    uint32_t wrong = 0, switches = 0;
    for (const uint32_t o : expected) if (!found.count(o) && ++wrong <= 5) std::printf("  %X was not found\n", o);
    for (const uint32_t o : found) if (!expected.count(o) && ++wrong <= 5) std::printf("  %X is no function\n", o);
    CHECK_EQ(wrong, 0u);
    for (const auto& [o, f] : r.analysis.functions) for (const auto& [at, to] : f.switches) switches += to.size() == 4;
    CHECK_EQ(switches, g_switches);
    CHECK(r.has(g.offset("fail")) && !r.at(g.offset("fail"))->returns);
    CHECK(seconds < 60);
}

TEST_MAIN_BEGIN
RUN(all_of_them);
TEST_MAIN_END
