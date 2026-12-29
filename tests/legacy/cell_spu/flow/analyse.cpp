// What nue_spu_recomp finds in programs of a few instructions: which words are code, where functions begin, where branches to a register go, and what it says about the rest.
#include "nue_legacy/cell_spu/host.hpp"
#include "nue_test.h"
#include "recomp/unit.hpp"
#include "spu_asm.hpp"

#include <functional>

using namespace nue::legacy::cell_spu;
using namespace nue::legacy::cell_spu::test;
using tool::Unit;

namespace {
Unit analysed(const Assembler& a, const std::function<void(tool::Options&)>& options = nullptr) {
    Unit u;
    u.options.file = "small.elf";
    if (options) options(u.options);
    std::string error;
    const bool good = tool::take_program(u, a.elf(a.base()), &error);
    if (!good) std::printf("  %s\n", error.c_str());
    CHECK(good);
    tool::find_functions(u);
    return u;
}
std::vector<uint32_t> starts(const Unit& u) {
    std::vector<uint32_t> all;
    for (const auto& [start, f] : u.functions) all.push_back(start);
    return all;
}
using Places = std::vector<uint32_t>;
void frame(Assembler& a) { a.i(Op::stqd, 0, 16, 1), a.i(Op::stqd, 1, -32, 1), a.i(Op::ai, 1, 1, -32), a.i(Op::ai, 1, 1, 32), a.i(Op::lqd, 0, 16, 1), a.back(); }

// Code ends where nothing leads any more, whatever follows.
TEST_CASE(ends_at_the_last_instruction) {
    Assembler a(0x100);
    const Label f = a.label();
    a.call(f);
    a.back();
    a.quad(0x1C004183, 0x1C004183, 0x35000000, 0x1C004183);         // these are instructions, and nothing leads to them
    a.bind(f);
    a.back();
    a.i(Op::ai, 3, 3, 1), a.back();
    const Unit u = analysed(a, [](tool::Options& o) { o.end = 0x120; });
    CHECK(starts(u) == (Places{0x100, 0x118}));
    CHECK_EQ(u.end, 0x11Cu);
    CHECK(u.problems.empty());
    CHECK_STR(u.program.name.c_str(), "small");
    CHECK_STR(u.functions.at(0x118).name.c_str(), "small_00118");
}

TEST_CASE(the_next_instruction_is_no_function) {
    Assembler a(0x100);
    a.i(Op::brsl, 5, 4);                                            // where am I?
    a.i(Op::ai, 5, 5, 8);
    const Label self = a.bound();
    a.to(Op::br, self);
    a.i(Op::ai, 5, 5, 8), a.back();
    const Unit u = analysed(a);
    CHECK(starts(u) == (Places{0x100}));
    CHECK_EQ(u.code.count(), size_t(3));                            // a branch to itself ends it
    CHECK(u.functions.at(0x100).entries == (std::set<uint32_t>{0x108}));
}

TEST_CASE(addresses_that_are_made) {
    Assembler a(0x100);
    const Label f = a.label(), g = a.label(), h = a.label(), data = a.label();
    a.to(Op::ila, 3, f);                                            // the function goes to somebody else, as a parameter
    a.i(Op::ilhu, 4, 0), a.to(Op::iohl, 4, g);
    a.to(Op::lqr, 5, data);
    a.stop(1);
    a.skip_to(0x120);
    a.bind(f), frame(a);
    a.word(0), a.word(0);
    a.bind(g), frame(a);
    a.word(0), a.word(0);
    a.bind(h), frame(a);
    a.word(0), a.word(0);
    a.i(Op::ai, 3, 3, 1), a.back();                                 // no frame, and nothing says that it is one
    a.align(16);
    a.bind(data);
    a.word(7), a.word_of(h), a.word(0), a.word(0);
    const Unit u = analysed(a);
    CHECK(starts(u) == (Places{0x100, 0x120, 0x140, 0x160}));
    CHECK_EQ(u.end, 0x178u);
    CHECK(u.problems.empty());
}

// Behind a stop there may be more of the program, or a table: addresses are the codes of stops.
TEST_CASE(what_follows_a_stop) {
    for (const bool table : {false, true}) {
        Assembler a(0x100);
        a.stop(0x10);
        if (table) a.i(Op::lnop), a.word(0x120), a.word(0x12345), a.word(0x100);
        else a.i(Op::lnop), a.i(Op::ai, 3, 3, 1), a.back();
        CHECK_EQ(analysed(a).code.count(), table ? size_t(1) : size_t(4));
    }
}

// The one table behind the branch without any code that would say what it is, and one that is too short for that.
TEST_CASE(words_behind_a_branch) {
    for (const int32_t entries : {3, 2}) {
        for (const bool relative : {false, true}) {
            Assembler a(0x100);
            a.i(Op::bi, 9);
            const uint32_t table = a.here(), first = table + uint32_t(entries) * 4;
            for (int32_t n = 0; n < entries; ++n) a.word(first + uint32_t(n) * 8 - (relative ? table : 0));
            for (int32_t n = 0; n < entries; ++n) a.i(Op::ai, 3, 3, n), a.back();
            const Unit u = analysed(a);
            CHECK_EQ(u.targets.contains(0x100), entries == 3);
            CHECK_EQ(u.code.count(), entries == 3 ? size_t(7) : size_t(1));
            CHECK(starts(u) == (Places{0x100}));
            if (entries == 3) CHECK(u.targets.at(0x100) == (Places{first, first + 8, first + 16}));
        }
    }
}

TEST_CASE(tables_of_the_configuration) {
    Assembler a(0x100);
    a.i(Op::bi, 9);
    a.skip_to(0x200);
    for (int n = 0; n < 4; ++n) a.i(Op::ai, 3, 3, n), a.back();
    const Unit labels = analysed(a, [](tool::Options& o) { o.tables[0x100].labels = {0x200, 0x218}; });
    CHECK_EQ(labels.code.count(), size_t(5));
    CHECK(labels.functions.at(0x100).entries == (std::set<uint32_t>{0x200, 0x218}));
    const Unit functions = analysed(a, [](tool::Options& o) { o.functions = {0x208}, o.entries = {0x210}; });
    CHECK(starts(functions) == (Places{0x100, 0x208, 0x210}));
    const Unit outside = analysed(a, [](tool::Options& o) { o.functions = {0x3000}; });
    CHECK_EQ(outside.problems.size(), size_t(1));
}

// What two functions share belongs to the one it lies behind, and the other one goes there.
TEST_CASE(shared_ends) {
    Assembler a(0x100);
    const Label f = a.label(), g = a.label(), end = a.label();
    a.call(f), a.call(g), a.stop(1);
    a.bind(f);
    a.i(Op::ai, 3, 3, 1), a.to(Op::br, end);
    a.bind(g);
    a.i(Op::ai, 3, 3, 2);
    a.bind(end);
    a.i(Op::ai, 3, 3, 3), a.back();
    const Unit u = analysed(a);
    CHECK(starts(u) == (Places{0x100, 0x10C, 0x114}));
    CHECK_EQ(u.functions.at(0x10C).code.size(), size_t(2));
    CHECK_EQ(u.functions.at(0x114).code.size(), size_t(3));
    CHECK(u.functions.at(0x114).entries == (std::set<uint32_t>{0x118}));
    CHECK(tool::translate(u, u.functions.at(0x10C)).find("SPU_TAIL(small_00114, 0x118);") != std::string::npos);
}

TEST_CASE(circles) {
    Assembler a(0x100);
    const Label f = a.label(), g = a.label(), h = a.label();
    a.call(f), a.stop(1);
    a.bind(f), a.call(g), a.back();
    a.bind(g), a.to(Op::brz, 3, h), a.call(f), a.bind(h), a.back();
    const Unit u = analysed(a);
    CHECK_EQ(u.functions.at(0x108).circle, u.functions.at(0x110).circle);
    CHECK(u.functions.at(0x100).circle != u.functions.at(0x108).circle);
    CHECK(tool::translate(u, u.functions.at(0x100)).find("SPU_CALL(small_00108, 0x104);") != std::string::npos);
    CHECK(tool::translate(u, u.functions.at(0x110)).find("SPU_CALL_DEEP(small_00108, 0x118);") != std::string::npos);
}

// Registers go through locals: taken when somebody reads them, given back where the function leaves, and not in between.
TEST_CASE(registers) {
    Assembler a(0x100);
    a.i(Op::ai, 3, 4, 1);
    a.i(Op::ai, 3, 3, 2);
    a.i(Op::il, 5, 7);
    a.back();
    const Unit u = analysed(a);
    const std::string text = tool::translate(u, u.functions.at(0x100));
    CHECK_STR(text.c_str(),
              "SPU_FUNC(small_00100) {\n"
              "    SPU_ENTER();\n"
              "    SPURegister r0, r3, r4, r5;\n"
              "    r0 = ctx.r[0]; r4 = ctx.r[4];\n"
              "    r3 = spu_ai(r4, 1);\n"
              "    r3 = spu_ai(r3, 2);\n"
              "    r5 = spu_il(7);\n"
              "    ctx.r[3] = r3; ctx.r[5] = r5;\n"
              "    SPU_GO(r0.u32[3]);\n"
              "}\n");
}

// A program may be one from top to bottom, and go round at the end of the local store.
TEST_CASE(round_the_end) {
    Unit u;
    u.options.file = "whole.bin", u.options.address = 0, u.options.entry = 0x3FFF8;
    std::vector<uint8_t> all(kLocalStore);
    const auto put = [&](uint32_t at, uint32_t word) { for (int n = 0; n < 4; ++n) all[at + uint32_t(n)] = uint8_t(word >> (24 - 8 * n)); };
    put(0x3FFF8, *isa::encode(Op::ai, {3, 3, 1})), put(0x3FFFC, *isa::encode(Op::ai, {3, 3, 2})), put(0, *isa::encode(Op::ai, {3, 3, 3})), put(4, *isa::encode(Op::bi, {0}));
    std::string error;
    CHECK(tool::take_program(u, all, &error));
    tool::find_functions(u);
    CHECK_EQ(u.code.count(), size_t(4));
    CHECK(starts(u) == (Places{0x3FFF8}));
    CHECK(tool::translate(u, u.functions.at(0x3FFF8)).find("goto at_00000;") != std::string::npos);
}

// All zeros, all ones, noise: no program at all, and nothing that ends the tool.
TEST_CASE(no_program) {
    uint32_t v = 1;
    for (const int kind : {0, 1, 2, 3, 4, 5, 6, 7}) {
        Unit u;
        u.options.file = "noise.bin", u.options.address = 0;
        std::vector<uint8_t> all(kLocalStore);
        for (uint8_t& b : all) v ^= v << 13, v ^= v >> 17, v ^= v << 5, b = kind == 0 ? 0 : kind == 1 ? 0xFF : uint8_t(v >> 11);
        std::string error;
        CHECK(tool::take_program(u, all, &error));
        tool::find_functions(u);
        size_t bytes = 0;
        for (const auto& [start, f] : u.functions) bytes += tool::translate(u, f).size();
        CHECK(kind > 1 || u.functions.size() == 1);
        CHECK(bytes > 0);
    }
}
}  // namespace

TEST_MAIN_BEGIN
RUN(ends_at_the_last_instruction);
RUN(the_next_instruction_is_no_function);
RUN(addresses_that_are_made);
RUN(what_follows_a_stop);
RUN(words_behind_a_branch);
RUN(tables_of_the_configuration);
RUN(shared_ends);
RUN(circles);
RUN(registers);
RUN(round_the_end);
RUN(no_program);
TEST_MAIN_END
