// A program of the size of a real one: 20,000 functions in both states, with loops, literals, switches, tail calls, shared endings and callbacks, of which the analysis is told
// the first. It has to find all of them, and in a time that a person waits for.
#include "a32/switches/analysis.hpp"

#include <chrono>

using namespace analysis_test;

constexpr uint32_t kFunctions = 20000;
static std::string name(uint32_t n) { return "f" + std::to_string(n); }
static bool in_thumb(uint32_t n) { return n % 3 == 2; }

static void arm_function(A32Asm& a, uint32_t n) {
    const std::string f = name(n);
    a.push(0x4070);
    a.mov(4, reg(0));
    a.ldr_value(5, 0x10000000 + n * 4);
    a.label(f + ".loop");
    a.ldr(1, 5, 0);
    a.add(6, 6, reg(1));
    a.subs(4, 4, imm(1));
    a.b(f + ".loop", NE);
    a.cmp(6, imm(7));                                                   // behind the loop it is known that NE does not hold: a call with that condition would be dead
    for (const uint32_t child : {2 * n + 1, 2 * n + 2}) if (child < kFunctions && child % 50 != 49) {
        if (in_thumb(child)) a.blx(name(child));
        else a.bl(name(child), child % 7 == 0 ? NE : AL);
    }
    if (n % 5 == 0) {                                                   // a switch
        a.cmp(6, imm(3));
        a.mem(Mem::LDR, 15, 15, reg(6, LSL, 2), At::Offset, true, LS);
        a.b(f + ".end");
        for (int k = 0; k < 4; ++k) a.word_of(f + "." + std::to_string(k));
        for (int k = 0; k < 4; ++k) { a.label(f + "." + std::to_string(k)); a.add(0, 0, imm(uint32_t(k) + 1)); a.b(f + ".end"); }
        a.label(f + ".end");
    }
    if (n % 11 == 0 && n + 1 < kFunctions && !in_thumb(n + 1)) { a.pop(0x4070); a.b(name(n + 1)); }       // a tail call
    else a.pop(0x8070);
    a.pool();
}
static void thumb_function(A32Asm& a, uint32_t n) {
    const std::string f = name(n);
    a.t_push(0x70, true);
    a.t_add3i(4, 0, 0);
    a.t_ldr_value(5, 0x10000000 + n * 4);
    a.label(f + ".loop");
    a.t_ldr(1, 5, 0);
    a.t_add3(6, 6, 1);
    a.t_sub(4, 1);
    a.t_b(f + ".loop", NE);
    for (const uint32_t child : {2 * n + 1, 2 * n + 2}) if (child < kFunctions && child % 50 != 49) {
        if (in_thumb(child)) a.t_bl(name(child));
        else a.t_blx(name(child));
    }
    a.t_pop(0x70, true);
    a.pool();
    a.align(4);
}

TEST_CASE(all_of_them) {
    A32Asm a(0x02000000);
    for (uint32_t n = 0; n < kFunctions; ++n) {
        a.label(name(n));
        if (in_thumb(n)) thumb_function(a, n);
        else arm_function(a, n);
    }
    a.label("callbacks");                                               // the ones that no function calls
    for (uint32_t n = 49; n < kFunctions; n += 50) { a.word_of(name(n), in_thumb(n)); if (n % 100 == 99) a.word(n); }
    Program p = program(a, Isa::V5TE, 0x02000000);
    p.entry = 0x02000000;
    const auto start = std::chrono::steady_clock::now();
    const Found f = analysed(p);
    const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
    std::printf("  %.2f s for %zu functions in %zu bytes\n", seconds, f.analysis.functions.size(), p.segments[0].bytes.size());
    for (const std::string& n : f.unit.notes) if (&n - f.unit.notes.data() < 8) std::printf("  %s\n", n.c_str());
    CHECK(f.clean());
    CHECK_EQ(f.analysis.functions.size(), size_t(kFunctions));
    uint32_t missing = 0;
    for (uint32_t n = 0; n < kFunctions; ++n) if (!f.at(a.address(name(n)) | uint32_t(in_thumb(n)))) { if (++missing <= 5) std::printf("  %s was not found\n", name(n).c_str()); }
    CHECK_EQ(missing, 0u);
    CHECK(seconds < 60);
}

TEST_MAIN_BEGIN
    RUN(all_of_them);
TEST_MAIN_END
