// The program nue_arm_recomp as a developer meets it: what it writes and where, that it leaves files alone that did not change, what it says about a run, and what it
// answers to a program folder that is damaged or an option that does not fit.
#include "a32_asm.hpp"
#include "a64_asm.hpp"
#include "nue_test.h"
#include "tool/command.hpp"
#include "tool/statistics.hpp"

#include <algorithm>
#include <chrono>
#include <fstream>
#include <functional>
#include <sstream>

using namespace nue::legacy::arm;
using namespace nue::legacy::arm::tool;

static std::filesystem::path g_folder;
static Said g_said;

static std::string text_of(const std::filesystem::path& path) { std::ifstream in(path, std::ios::binary); std::stringstream s; s << in.rdbuf(); return s.str(); }
static void write(const std::filesystem::path& path, const std::string& text) { std::ofstream(path, std::ios::binary) << text; }
static bool has(const std::string& text, const std::string& what) { return text.find(what) != std::string::npos; }
static void same(const std::string& text, const std::string& wanted, int line) {
    CHECK(text == wanted);
    if (text != wanted) std::printf("  line %d: \"%s\" is not \"%s\"\n", line, text.c_str(), wanted.c_str());
}
static int run(const std::string& options, std::vector<std::string> more = {}) {
    write(g_folder / "options.toml", "program = \"p\"\nout = \"code\"\n" + options);
    g_said = {};
    more.insert(more.begin(), (g_folder / "options.toml").string());
    return command(more, g_said);
}
static void expect(int code, int wanted, const char* what) {
    CHECK_EQ(code, wanted);
    if (code != wanted) std::printf("  %s: %s%s", what, g_said.err.c_str(), g_said.out.c_str());
}
static std::vector<std::string> code_files_in(const std::filesystem::path& folder) {
    std::vector<std::string> names;
    for (const auto& e : std::filesystem::directory_iterator(folder)) if (const std::string n = e.path().filename().string(); n.ends_with(".cpp") && !n.ends_with(".module.cpp")) names.push_back(n);
    std::sort(names.begin(), names.end());
    return names;
}

// Six small ARM functions and one of Thumb, 0x40 bytes from each other. The last one goes wrong when `bad`: a word that is no instruction.
static Program arm_program(bool bad = false, uint32_t constant = 1) {
    using namespace arm_test;
    A32Asm a(0x08000000);
    Program p;
    p.name = "p";
    p.isa = Isa::V4T;
    p.entry = 0x08000000;
    for (uint32_t k = 0; k < 6; ++k) {
        a.align(0x40);
        p.functions.push_back({a.here(), 0, "f" + std::to_string(k), false});
        a.label("loop" + std::to_string(k));
        a.add(0, 0, imm(k == 3 ? constant : 1));
        a.subs(1, 1, imm(1));
        a.b("loop" + std::to_string(k), NE);
        if (bad && k == 5) a.word(0xE6000010);                          // the space that the v4t leaves undefined
        a.bx(14);
    }
    a.align(0x40);
    p.functions.push_back({a.here() | 1, 0, "thumb", false});
    a.t_add(0, 2);
    a.t_bx(14);
    Segment s;
    s.name = "rom";
    s.address = 0x08000000;
    s.execute = true;
    s.bytes = a.finish();
    s.size = s.bytes.size();
    p.segments.push_back(std::move(s));
    return p;
}
static void put(const Program& p) {
    std::string error;
    std::filesystem::remove_all(g_folder / "p");
    CHECK(save(p, g_folder / "p", &error));
}

TEST_CASE(wrong_calls) {
    const auto call = [](std::vector<std::string> arguments) { g_said = {}; return command(arguments, g_said); };
    CHECK(call({}) == 2 && has(g_said.err, "usage: nue_arm_recomp"));
    CHECK(call({"a.toml", "b.toml"}) == 2 && has(g_said.err, "b.toml is a second"));
    CHECK(call({"a.toml", "--stat"}) == 2 && has(g_said.err, "there is no --stat"));
    CHECK(call({"--help"}) == 0 && has(g_said.out, "--list") && g_said.err.empty());
    CHECK(call({(g_folder / "nowhere.toml").string()}) == 1 && has(g_said.err, "no such file"));
}
TEST_CASE(files_and_time_stamps) {
    put(arm_program());
    std::filesystem::remove_all(g_folder / "code");
    expect(run("files = 7\n"), 0, "first run");
    CHECK(has(g_said.out, "p: 7 functions, "));
    CHECK_EQ(code_files_in(g_folder / "code").size(), 7u);
    CHECK(has(text_of(g_folder / "code" / "p.3.cpp"), "A32_FUNC(p_080000C0) {") && has(text_of(g_folder / "code" / "p.6.cpp"), "A32_FUNC(p_08000180t) {"));
    CHECK(has(text_of(g_folder / "code" / "p_config.h"), "#define A32_ARCH 4") && has(text_of(g_folder / "code" / "p.module.cpp"), "p_module"));

    // Every file gets an old date. The same run leaves all of them; a change in one function gives a new date to its file, and to the module with the checksum.
    const auto old = std::filesystem::last_write_time(g_folder / "code" / "p.h") - std::chrono::hours(48);
    const auto age = [&] { for (const auto& e : std::filesystem::directory_iterator(g_folder / "code")) std::filesystem::last_write_time(e.path(), old); };
    const auto renewed = [&] {
        std::string names;
        std::vector<std::string> list;
        for (const auto& e : std::filesystem::directory_iterator(g_folder / "code")) if (std::filesystem::last_write_time(e.path()) > old + std::chrono::hours(1)) list.push_back(e.path().filename().string());
        std::sort(list.begin(), list.end());
        for (const std::string& n : list) names += n + " ";
        return names;
    };
    age();
    expect(run("files = 7\n"), 0, "the same again");
    same(renewed(), "", __LINE__);
    put(arm_program(false, 5));
    expect(run("files = 7\n"), 0, "one constant changed");
    same(renewed(), "p.3.cpp p.module.cpp ", __LINE__);
    age();
    expect(run("files = 7\nlandings = \"none\"\ncomments = false\n"), 0, "another option");
    CHECK(has(renewed(), "p.0.cpp ") && !has(renewed(), "p_config.h") && !has(renewed(), "p.h "));
}
TEST_CASE(one_file_for_so_many_functions) {
    put(arm_program());
    std::filesystem::remove_all(g_folder / "code");
    expect(run("files = 0\nfunctions_per_file = 2\n"), 0, "two in a file");
    CHECK_EQ(code_files_in(g_folder / "code").size(), 4u);
    CHECK(has(text_of(g_folder / "code" / "p.0.cpp"), "A32_FUNC(p_08000040)") && has(text_of(g_folder / "code" / "p.3.cpp"), "A32_FUNC(p_08000180t)"));
    // Fewer files: the old ones go. What somebody else wrote stays, whatever it is called.
    write(g_folder / "code" / "p.9.cpp", "// by hand\n");
    write(g_folder / "code" / "q.3.cpp", "// Written by nue_arm_recomp.\n");
    write(g_folder / "code" / "p.03.cpp", "// Written by nue_arm_recomp.\n");
    expect(run("files = 0\nfunctions_per_file = 5\n"), 0, "five in a file");
    CHECK((code_files_in(g_folder / "code") == std::vector<std::string>{"p.0.cpp", "p.03.cpp", "p.1.cpp", "p.9.cpp", "q.3.cpp"}));
    expect(run("files = 0\n"), 0, "all in one");
    CHECK(!std::filesystem::exists(g_folder / "code" / "p.1.cpp") && has(text_of(g_folder / "code" / "p.0.cpp"), "A32_FUNC(p_08000180t)"));
    std::filesystem::remove_all(g_folder / "code");
}
TEST_CASE(what_a_run_says) {
    put(arm_program());
    std::filesystem::remove_all(g_folder / "code");
    expect(run("comments = false\n", {"--stats", "--list"}), 0, "statistics");
    const std::string counted = text_of(g_folder / "code" / "p.0.cpp"), said = g_said.out;
    CHECK(has(said, "program       p, v4t\nfunctions     7\n") && has(said, "\ninstructions  26\n") && has(said, "\ncode files    1\nunresolved    0\nnotes "));
    CHECK(has(said, "  08000040            4 ") && has(said, "  p_08000040  f1\n") && has(said, "  08000181            2 ") && has(said, "  p_08000180t  thumb\n"));
    // To count needs the comments; the files are the ones that comments = false makes.
    expect(run("comments = false\n"), 0, "without statistics");
    CHECK(text_of(g_folder / "code" / "p.0.cpp") == counted && !has(counted, "// 0800"));
    expect(run("", {"--stats"}), 0, "with comments");
    CHECK(has(text_of(g_folder / "code" / "p.0.cpp"), "    // 08000000 ") && has(g_said.out, "\ninstructions  26\n"));
    // Another run with the same input says the same.
    const std::string before = g_said.out;
    expect(run("", {"--stats"}), 0, "again");
    same(g_said.out, before, __LINE__);

    expect(run("registers_as_locals = true\n", {"--stats"}), 0, "registers");
    CHECK(has(g_said.out, "\nin locals     6 functions with ") && has(g_said.out, "not understood: 0; nothing to gain: 1\n"));
    CHECK(has(text_of(g_folder / "code" / "p.0.cpp"), "r0_ = r0_ + 0x1u;") && has(text_of(g_folder / "code" / "p.0.cpp"), "#define A32_POLL_KEEPING"));
}
TEST_CASE(problems) {
    put(arm_program(true));
    expect(run("", {"--stats"}), 1, "a word that is no instruction");
    CHECK(has(g_said.err, "08000") && has(g_said.err, "ERROR: failing because of the problems above") && has(g_said.out, "\nunresolved    1\n         1  "));
    expect(run("allow_problems = true\n"), 0, "allowed");
    CHECK(has(g_said.err, "08000") && !has(g_said.err, "ERROR") && has(g_said.out, " 1 problems, "));

    same(reason("f_1000: no instruction at 1010 (C4001234)"), "no instruction at # (#)", __LINE__);
    same(reason("bad_1000: refused: 1008 f8408421 ldr x1, [x1], #8: the base is written back"), "refused: ldr: the base is written back", __LINE__);
    same(reason("p_02000800: not translated: 02000804 setend be"), "not translated: setend", __LINE__);
    same(reason("p_02000800: 02000810 add pc, pc, r0, lsl #2: a jump through a table, and nothing before it says how long the table is. If this is all\nswitch = "),
              "add: a jump through a table, and nothing before it says how long the table is", __LINE__);
    same(reason("p_1000: 1010: a jump to a place that is worked out from something unknown, x8"), "#: a jump to a place that is worked out from something unknown, x8", __LINE__);
    same(reason("[[switch]]: there is no br at 1010"), "[[switch]]: there is no br at #", __LINE__);
    same(reason("[cycles]: nothing costs what is called add"), "[cycles]: nothing costs what is called add", __LINE__);
    same(reason("landing_points: DEADBEEF is in no function"), "landing_points: # is in no function", __LINE__);
}
TEST_CASE(options_that_do_not_fit) {
    put(arm_program());
    expect(run("vectors_as_locals = true\n"), 1, "vectors of a 32-bit program");
    CHECK(has(g_said.err, "line 3: vectors_as_locals: p is a program of the v4t"));
    expect(run("\nregisters_as_locals = 16\n"), 1, "too many registers");
    CHECK(has(g_said.err, "line 4: registers_as_locals"));
    expect(run("check_returns = true\n", {"--stats"}), 0, "an option of the other set");
    CHECK(has(g_said.out, "check_returns is for 64-bit code and does nothing here"));

    // bl to code that never looks at the return address. The option takes the address of the bl, and only that.
    using namespace arm_test;
    A32Asm a(0x08000000);
    Program p = arm_program();
    p.functions = {{0x08000001, 0, "far", false}};
    p.entry = kNowhere;
    a.t_push(0, true);
    a.t_bl("on");
    a.half(0xDE00);                                                     // udf: nobody gets here
    a.align(4);
    a.label("on");
    a.t_mov(0, 7);
    a.t_bx(14);
    p.segments[0].bytes = a.finish();
    p.segments[0].size = p.segments[0].bytes.size();
    put(p);
    expect(run("long_branches = [0x08000002]\n", {"--list"}), 0, "a far branch");
    CHECK(has(g_said.out, "  p_08000000t  far\n"));
    expect(run("long_branches = [0x08000000]\n"), 1, "no far branch");
    CHECK(has(g_said.err, "long_branches: there is no Thumb bl at 8000000"));

    p.isa = Isa::V6K;
    put(p);
    expect(run("long_branches = [0x08000002]\nmemory = \"pages\"\n"), 1, "pages for an ARM11");
    CHECK(has(g_said.err, "line 4: memory: a program of the v6k has flat memory"));
}
TEST_CASE(wide_programs) {
    arm_test::A64Asm a;
    a.label("loop");
    a.add(0, 0, 3);
    a.subs(1, 1, 1);
    a.b_cond("loop", 1);
    a.ret();
    Program p;
    p.name = "p";
    p.isa = Isa::A64;
    p.relocatable = true;
    Segment s;
    s.name = ".text";
    s.execute = true;
    s.bytes = a.finish();
    s.size = 0x1000;
    p.segments.push_back(std::move(s));
    p.functions = {{0, 16, "count", false}};
    put(p);
    std::filesystem::remove_all(g_folder / "code");
    expect(run("comments = false\nregisters_as_locals = 2\nlandings = \"all\"\n", {"--stats", "--list"}), 0, "64-bit");
    CHECK(has(g_said.out, "program       p, a64\nfunctions     1\n") && has(g_said.out, "\ninstructions  4\n") && has(g_said.out, "landings is for 32-bit code and does nothing here"));
    CHECK(has(g_said.out, "  00000000            4 ") && has(g_said.out, "         3  p_0  count\n"));                       // x0, x1 and the flags
    const std::string text = text_of(g_folder / "code" / "p.0.cpp");
    CHECK(has(text, "x0_ = x0_ + 0x3ull;") && has(text, "a64_local_subs<uint64_t>(n_, z_, c_, l_, x1_, ") && !has(text, "// 0 "));
}
TEST_CASE(damaged_folders) {
    const std::filesystem::path text = g_folder / "p" / "program.txt", image = g_folder / "p" / "image.bin";
    const auto refused = [&](const char* what) {
        const int code = run("");
        const bool good = code == 1 && has(g_said.err, "ERROR: ") && has(g_said.err, what);
        CHECK(good);
        if (!good) std::printf("  wanted \"%s\", got %d %s\n", what, code, g_said.err.c_str());
    };
    std::filesystem::remove_all(g_folder / "code");
    std::filesystem::remove_all(g_folder / "p");
    refused("there is no program in");
    put(arm_program());
    std::filesystem::remove(image);
    refused("image.bin");
    put(arm_program());
    std::filesystem::resize_file(image, 100);
    refused("image.bin ends inside this segment");
    put(arm_program());
    write(image, text_of(image) + "more");
    refused("4 bytes more");
    put(arm_program());
    write(text, text_of(text) + "functoin 8000000 0\n");
    refused("unknown word functoin");
    put(arm_program());
    write(text, "nue-arm-program 0\n");
    refused("program.txt:1: not of this version");
    write(text, "");
    refused("empty");
    CHECK(!std::filesystem::exists(g_folder / "code"));                 // nothing was written
    // Whole, but there is no code in it.
    Program p = arm_program();
    p.functions.clear();
    p.entry = kNowhere;
    put(p);
    refused("no code in");
}

TEST_MAIN_BEGIN
    g_folder = std::filesystem::temp_directory_path() / "nue_test_arm_tool";
    std::filesystem::remove_all(g_folder);
    std::filesystem::create_directories(g_folder);
    RUN(wrong_calls);
    RUN(files_and_time_stamps);
    RUN(one_file_for_so_many_functions);
    RUN(what_a_run_says);
    RUN(problems);
    RUN(options_that_do_not_fit);
    RUN(wide_programs);
    RUN(damaged_folders);
    std::filesystem::remove_all(g_folder);
TEST_MAIN_END
