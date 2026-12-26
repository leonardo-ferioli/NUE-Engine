// The analysis and the emitter as a library: what the tool finds in a program, and what it refuses.
#include "legacy/x86/asm.hpp"
#include "nue_test.h"
#include "recomp/emitter.hpp"

using namespace x86_test;
using namespace nue::legacy::x86::tool;

static Unit unit_of(Asm& a, uint32_t entry) {
    Unit u;
    u.program.name = "t";
    u.program.entry = entry;
    a.finish();
    u.program.sections.push_back({".text", a.base, uint32_t(a.out.size()), true, false, a.out});
    return u;
}
static void analyse(Unit& u) { u.decoder = std::make_unique<Decoder>(u.program); find_functions(u); }

TEST_CASE(bodies) {
    Asm a(0x1000);
    a.label("main"); a.call("one"); a.call("two"); a.ret(); a.align(16);
    a.label("one"); a.op(ZYDIS_MNEMONIC_TEST, {eax, eax}); a.jcc(4, "shared"); a.op(ZYDIS_MNEMONIC_INC, {eax}); a.label("shared"); a.op(ZYDIS_MNEMONIC_NOT, {eax}); a.ret(); a.align(16);
    a.label("two"); a.op(ZYDIS_MNEMONIC_DEC, {eax}); a.jmp("shared"); a.align(16);              // into the middle of one: both have that code
    Unit u = unit_of(a, a.at("main"));
    analyse(u);
    CHECK_EQ(u.functions.size(), size_t(3));
    CHECK_EQ(u.functions.at(a.at("one")).code.size(), size_t(5));
    CHECK_EQ(u.functions.at(a.at("two")).code.size(), size_t(4));
    CHECK(u.functions.at(a.at("two")).labels.contains(a.at("shared")));
    CHECK(u.functions.at(a.at("two")).labels.contains(a.at("two")));                           // its first instruction in the text is of one
    for (const auto& [address, f] : u.functions) translate(u, f);
    CHECK(u.problems.empty());
}

TEST_CASE(refuses) {
    Asm a(0x1000);
    a.label("main"); a.raw({0x0F, 0x01, 0xD0}); a.jmp("away"); a.ret();                        // xgetbv: not of this processor
    a.labels["away"] = 0x9000;                                                                  // and a jump out of the program
    Unit u = unit_of(a, a.at("main"));
    analyse(u);
    const std::string text = translate(u, u.functions.at(0x1000));
    CHECK_EQ(u.problems.size(), size_t(2));
    CHECK(text.find("X86_TRAP(0x1000u") != std::string::npos);
}

TEST_MAIN_BEGIN
    RUN(bodies);
    RUN(refuses);
TEST_MAIN_END
