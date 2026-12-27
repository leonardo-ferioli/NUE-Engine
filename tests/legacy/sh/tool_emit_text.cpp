// The emitter by itself, on analyses written by hand: what a real one never gives it, or what shows only in the text. What the code does when it runs is in test_pipeline_*.cpp.
#include "asm/assembler.hpp"
#include "emit/flow_cost.hpp"
#include "emit/flow_function.hpp"
#include "emit/out_file.hpp"
#include "nue_legacy/sh/module.hpp"
#include "nue_test.h"

#include <chrono>
#include <filesystem>
#include <fstream>
#include <iterator>

using namespace nue::legacy::sh;
using namespace nue::legacy::sh::recomp;
using test::Assembler;
using enum test::Reg;

namespace fs = std::filesystem;

// A program with the functions that a test describes. All of it is one block for each function unless the test says otherwise.
struct Bench {
    Program program;
    Config config;
    Analysis analysis;
    Problems problems;
    std::set<uint32_t> hooked;

    explicit Bench(Assembler& a, const std::string& name = "main") : program(a.program(name)) { config.name = "bench"; }
    GuestFunction& function(uint32_t address, std::vector<Block> blocks, std::set<uint32_t> labels = {}, const std::string& name = "", uint32_t section = 0) {
        GuestFunction f;
        f.section = section;
        f.address = address;
        f.name = name;
        f.blocks = std::move(blocks);
        f.labels = std::move(labels);
        analysis.by_address[address].push_back(analysis.functions.size());
        analysis.functions.push_back(std::move(f));
        return analysis.functions.back();
    }
    std::string text(size_t index = 0) {
        const Names names(program, config, analysis);
        return FunctionWriter(program, config, analysis, names, index, problems, hooked).write();
    }
};
static unsigned count(const std::string& text, const std::string& part) {
    unsigned n = 0;
    for (size_t at = text.find(part); at != std::string::npos; at = text.find(part, at + part.size())) ++n;
    return n;
}
static bool holds(const std::string& text, const std::string& part) {
    if (count(text, part)) return true;
    std::printf("---- not there: %s\n%s----\n", part.c_str(), text.c_str());
    return false;
}

TEST_CASE(a_loop_with_time) {
    Assembler a(0x1000, Profile::sh2);
    a.mov(0, r0);                                                  // 1000
    a.load_inc(32, r4, r1);                                        // 1002
    a.op(isa::Op::mul_l, r1, r1);                                  // 1004
    a.dt(r5);                                                      // 1006
    a.half(isa::encode(isa::Op::bf_s, 0, 0, 0xFB));                // 1008: bf/s 1002
    a.add(r1, r0);                                                 // 100A
    a.rts(); a.nop();                                              // 100C
    Bench b(a);
    b.config.checkpoints = true;
    b.function(0x1000, {{0x1000, 0x1010}}, {0x1002});
    const std::string text = b.text();
    CHECK(holds(text, "SH_WEAK_FUNC(sub_00001000) { SH_LEAVE_TO(sub_00001000_original) }"));
    CHECK(holds(text, "SH_ENTER(0x00001000)\n    SH_CHECKPOINT(0x00001000, 0)\n"));
    CHECK(holds(text, "    ctx.cycles += 1u;\nloc_00001002:\n"));  // who falls into the loop has paid for what came before
    CHECK(holds(text, "ctx.r[0] += ctx.r[1];"));
    CHECK(holds(text, "if (!t) { SH_CHECKPOINT(0x00001002, 6) goto loc_00001002; }"));                   // a product counts two
    CHECK(holds(text, "ctx.cycles += 8u; SH_RETURN(target)"));
    CHECK(holds(text, "// 00001008: bf/s 0x1002 ; add r1,r0\n"));
    CHECK(holds(text, "SH_RESUME_CASE(00001002)\n    SH_RESUME_END\n}\n"));
    CHECK(b.problems.list().empty());

    // The same loop when the analysis says that it only waits, for sure and if its pointers are memory.
    b.analysis.functions[0].idle = {0x1008};
    CHECK(holds(b.text(), "SH_IDLE(0x00001002, 6) goto loc_00001002;"));
    b.analysis.functions[0].idle.clear();
    b.analysis.functions[0].idle_if[0x1008] = {{4, 0}, {16, 8}};
    CHECK(holds(b.text(), "if (SH_MEMORY::direct(ctx.r[4]) && SH_MEMORY::direct(ctx.gbr + 8u)) { SH_IDLE(0x00001002, 6) } else { SH_CHECKPOINT(0x00001002, 6) }"));
    // Without a clock nothing of it is there.
    b.config.checkpoints = false;
    const std::string timeless = b.text();
    CHECK(count(timeless, "cycles") == 0 && count(timeless, "SH_CHECKPOINT") == 0 && count(timeless, "SH_IDLE") == 0);
}

TEST_CASE(a_leaf_does_not_look_at_the_time) {
    Assembler a(0x1000, Profile::sh4);
    a.rts(); a.add(1, r4);
    Bench b(a);
    b.config.checkpoints = true;
    b.function(0x1000, {{0x1000, 0x1004}});
    const std::string text = b.text();
    CHECK_EQ(count(text, "SH_CHECKPOINT"), 0u);
    CHECK(holds(text, "{ const uint32_t target = ctx.pr; ctx.r[4] += 0x1u; ctx.cycles += 2u; SH_RETURN(target) }"));
}

TEST_CASE(refused_slots) {
    for (const bool allow : {false, true}) {
        Assembler a(0x1000, Profile::sh4);
        a.rts(); a.op(isa::Op::mova, 0, 0, 1);                     // counts from the program counter: the SH-4 refuses it
        a.rts(); a.rts();
        a.nop(); a.nop();
        Bench b(a);
        b.config.allow_unresolved = allow;
        b.function(0x1000, {{0x1000, 0x1004}});
        b.function(0x1004, {{0x1004, 0x1008}});
        std::string text = b.text(0);
        text += b.text(1);
        CHECK_EQ(b.problems.list().size(), size_t(2));
        if (b.problems.list().size() == 2) CHECK(b.problems.list()[0].address == 0x1002 && b.problems.list()[1].address == 0x1006);
        CHECK_EQ(count(text, "SH_UNIMPLEMENTED"), allow ? 2u : 0u);
        CHECK_EQ(count(text, "SH_RETURN(target)"), 2u);
    }
}

TEST_CASE(an_instruction_that_nobody_knows) {
    Assembler a(0x1000, Profile::sh2);
    a.mov(1, r0); a.half(0); a.rts(); a.nop();
    Bench b(a);
    b.config.allow_unresolved = true;
    b.function(0x1000, {{0x1000, 0x1008}});
    CHECK(holds(b.text(), "SH_UNIMPLEMENTED(0x00001002, \".word 0x0000 is not an instruction of this processor\"); SH_EXPECT(0x00001002)"));
    CHECK(b.problems.list().size() == 1 && b.problems.list()[0].address == 0x1002);
}

TEST_CASE(where_a_block_goes_on) {
    Assembler a(0x1000, Profile::sh2);
    a.nop(); a.nop();                                              // 1000: on to a function
    a.nop(); a.nop();                                              // 1004: on to where nothing is
    a.half(isa::encode(isa::Op::bt, 0, 0, 2)); a.rts(); a.nop(); a.nop();      // 1008: bt 1010
    a.rts(); a.nop();                                              // 1010
    Bench b(a);
    b.function(0x1000, {{0x1000, 0x1004}}, {}, "one");
    b.function(0x1004, {{0x1004, 0x1008}}, {}, "two").nowhere = {0x1008};
    b.function(0x1008, {{0x1008, 0x100E}}, {}, "three");
    b.function(0x1010, {{0x1010, 0x1014}}, {}, "four");
    CHECK(holds(b.text(0), "SH_TAIL_CALL(two, 0x00001004)"));
    CHECK(holds(b.text(1), "ctx.pc = 0x00001008u;\n    SH_UNIMPLEMENTED(0x00001008, \"the program goes on where there is no code\");\n    return;"));
    CHECK(holds(b.text(2), "if (ctx.t) { SH_TAIL_CALL(four, 0x00001010) }"));
    CHECK(b.problems.list().empty());
}

TEST_CASE(jump_tables) {
    Assembler a(0x1000, Profile::sh4);
    a.jmp(r0); a.nop();                                            // 1000
    a.rts(); a.nop();                                              // 1004
    a.rts(); a.mov(1, r0);                                         // 1008
    Bench b(a);
    b.config.checkpoints = true;
    GuestFunction& f = b.function(0x1000, {{0x1000, 0x1004}, {0x1004, 0x1008}, {0x1008, 0x100C}}, {0x1000, 0x1004, 0x1008});
    JumpTable t;
    t.jump = 0x1000;
    t.targets = {0x1008, 0x1000, 0x1004};
    t.view = 0x20000000;
    f.tables.push_back(t);
    const std::string text = b.text();
    CHECK(holds(text, "switch (target - 0x20000000u) {"));
    CHECK(holds(text, "case 0x00001008u: goto loc_00001008;"));
    CHECK(holds(text, "case 0x00001000u: SH_CHECKPOINT(0x00001000, 0) goto loc_00001000;"));                 // the time was charged before the switch
    CHECK(holds(text, "default: SH_SWITCH_MISS(0x00001000, target)"));
    CHECK_EQ(count(text, "ctx.cycles += 2u;"), 3u);
}

TEST_CASE(hooks) {
    Assembler a(0x1000, Profile::sh2);
    a.mov(1, r0); a.rts(); a.mov(2, r0);
    Bench b(a);
    b.config.hooks = {{0x1000, "first(ctx);  // with a comment"}, {0x1004, "second(ctx);"}, {0x1003, "never(ctx);"}};
    b.function(0x1000, {{0x1000, 0x1006}});
    const std::string text = b.text();
    CHECK(text.find("first(ctx)") < text.find("ctx.r[0] = 0x1u;"));
    CHECK(text.find("const uint32_t target") < text.find("second(ctx);") && text.find("second(ctx);") < text.find("ctx.r[0] = 0x2u;"));
    CHECK(b.hooked == (std::set<uint32_t>{0x1000, 0x1004}));
}

TEST_CASE(names) {
    CHECK(Names::identifier("operator new(unsigned)") == "operator_new_unsigned_");
    CHECK(Names::identifier("1ST_READ.BIN") == "f_1ST_READ_BIN");
    Assembler a(0x1000, Profile::sh4);
    for (int i = 0; i < 8; ++i) { a.rts(); a.nop(); }
    Bench b(a);
    b.program.sections.push_back(b.program.sections[0]);
    b.program.sections[1].name = "2.bin";
    b.program.sections.push_back(b.program.sections[1]);           // a third one that is called the same
    for (uint32_t s = 0; s < 3; ++s) b.function(0x1000, {{0x1000, 0x1004}}, {}, "", s);
    b.function(0x1004, {{0x1004, 0x1008}}, {}, "memcpy");
    b.function(0x1008, {{0x1008, 0x100C}}, {}, "_main");
    b.function(0x100C, {{0x100C, 0x1010}}, {}, "module");
    b.function(0x1010, {{0x1010, 0x1014}}, {}, "draw");
    b.function(0x1014, {{0x1014, 0x1018}}, {}, "draw");
    const Names names(b.program, b.config, b.analysis);
    const char* const expected[] = {"sub_00001000", "f_2_bin_sub_00001000", "f_2_bin_sub_00001000_00001000", "guest_memcpy", "guest_main", "main_module", "draw", "main_draw"};
    for (size_t i = 0; i < 8; ++i) CHECK_STR(names.of(i).c_str(), expected[i]);
    b.config.prefix = "g_";
    const Names prefixed(b.program, b.config, b.analysis);
    CHECK(prefixed.of(3) == "g_memcpy" && prefixed.of(0) == "g_sub_00001000" && prefixed.module() == "g_module");
    CHECK(Names::taken_by_the_host("switch") && Names::taken_by_the_host("target") && Names::taken_by_the_host("open") && !Names::taken_by_the_host("draw"));
}

static std::string content(const fs::path& path) {
    std::ifstream f(path, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
}

TEST_CASE(files) {
    const fs::path folder = fs::temp_directory_path() / ("nue_sh_emit_" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    Assembler a(0x1000, Profile::sh4);
    for (int i = 0; i < 4; ++i) { a.rts(); a.mov(i, r0); }
    Bench b(a);
    b.config.output = (folder / "deep" / "er").generic_string();
    b.config.files = 2;
    b.config.hooks = {{0x1003, "never(ctx);"}};
    for (uint32_t i = 0; i < 4; ++i) b.function(0x1000 + 4 * i, {{0x1000 + 4 * i, 0x1004 + 4 * i}});
    b.program.sections.push_back({"data", 0x2000, {1, 2, 3, 4}, false, false, {}});
    b.analysis.used = {{{0x1000, 6}, {0x1008, 8}}, {}};
    CHECK(write_output(b.program, b.config, b.analysis, b.problems));
    CHECK(b.problems.list().size() == 1 && b.problems.list()[0].address == 0x1003);                          // a hook that found no instruction
    const fs::path out = folder / "deep" / "er";
    const std::string header = content(out / "bench.h"), first = content(out / "bench.0.cpp"), second = content(out / "bench.1.cpp"), module = content(out / "bench.module.cpp");
    CHECK(holds(header, "#define SH_PROFILE ::nue::legacy::sh::Profile::sh4\n#include \"nue_legacy/sh/recomp.h\"\n#include \"nue_legacy/sh/ops/fpu.hpp\"\n#include \"nue_legacy/sh/ops/vector.hpp\"\n"));
    CHECK(holds(header, "SH_DECLARE(sub_0000100C) SH_DECLARE(sub_0000100C_original)\n"));
    CHECK(count(first, "SH_WEAK_FUNC") == 2 && count(second, "SH_WEAK_FUNC") == 2 && holds(second, "SH_WEAK_FUNC(sub_00001008)"));
    CHECK(holds(module, "{0xCu, 0x4u, &sub_0000100C},"));
    CHECK(holds(module, "{0x0u, 0x6u}, {0x8u, 0x8u},"));
    CHECK(count(module, "\"data\"") == 0 && count(module, "entries_1") == 0);
    char hash[32];
    const CodeRange ranges[] = {{0, 6}, {8, 8}};
    std::snprintf(hash, sizeof hash, "0x%016llXull", static_cast<unsigned long long>(code_hash(b.program.sections[0].bytes.data(), 16, ranges, 2)));
    CHECK(holds(module, hash));

    // Written again: what did not change keeps its time.
    const auto old = fs::last_write_time(out / "bench.0.cpp") - std::chrono::hours(1);
    fs::last_write_time(out / "bench.0.cpp", old);
    fs::last_write_time(out / "bench.1.cpp", old);
    b.analysis.functions[3].name = "last";
    CHECK(write_output(b.program, b.config, b.analysis, b.problems));
    CHECK(fs::last_write_time(out / "bench.0.cpp") == old);
    CHECK(fs::last_write_time(out / "bench.1.cpp") != old);
    // With fewer files the others go, and somebody else's stay.
    std::ofstream(out / "bench.2.cpp") << "// mine\n";
    b.config.files = 1;
    CHECK(write_output(b.program, b.config, b.analysis, b.problems));
    CHECK(count(content(out / "bench.0.cpp"), "SH_WEAK_FUNC") == 4);
    CHECK(!fs::exists(out / "bench.1.cpp") && fs::exists(out / "bench.2.cpp"));
    // A folder that cannot be made.
    b.config.output = (out / "bench.h" / "inside").generic_string();
    CHECK(!write_output(b.program, b.config, b.analysis, b.problems));
    std::error_code ignored;
    fs::remove_all(folder, ignored);
}

TEST_CASE(copies_in_the_configuration) {
    Config c;
    SectionConfig main;
    main.name = "main";
    main.changing_literals = {0x1008, 0x5000};
    main.ignored = {{0x100C, 4}};
    main.functions = {{0x1000, 0, "stub"}, {0x1004, 0, "inner"}};
    main.jump_tables[0x1002] = {0x1004, 0x5000};
    c.sections.push_back(main);
    c.copies.push_back({"copied", 0x1000, 0x8000, 0x10});
    describe_copies(&c);
    const SectionConfig* s = c.section("copied");
    CHECK(s != nullptr);
    if (!s) return;
    CHECK(s->changing_literals == std::set<uint32_t>{0x8008});
    CHECK(s->ignored.size() == 1 && s->ignored[0].address == 0x800C && s->ignored[0].size == 4);
    CHECK(s->functions.size() == 1 && s->functions[0].address == 0x8004);          // the first one is the copy's own beginning
    const auto table = s->jump_tables.find(0x8002);
    CHECK(table != s->jump_tables.end() && table->second == (std::vector<uint32_t>{0x8004, 0x5000}));
}

TEST_CASE(what_instructions_cost) {
    CHECK(cost_of(isa::Op::add) == 1 && cost_of(isa::Op::div1) == 1 && cost_of(isa::Op::mac_l) == 2 && cost_of(isa::Op::muls_w) == 2);
}

TEST_MAIN_BEGIN
RUN(a_loop_with_time);
RUN(a_leaf_does_not_look_at_the_time);
RUN(refused_slots);
RUN(an_instruction_that_nobody_knows);
RUN(where_a_block_goes_on);
RUN(jump_tables);
RUN(hooks);
RUN(names);
RUN(files);
RUN(copies_in_the_configuration);
RUN(what_instructions_cost);
TEST_MAIN_END
