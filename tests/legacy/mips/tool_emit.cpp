// The emitter as a library: names, the map of the consoles, the text of a function, the files. The analysis of each program is written here by hand, so that nothing but the emitter is under test; what the text does
// when it runs is the business of test_pipeline_*.cpp.
#include "emit/flow_constants.hpp"
#include "emit/flow_cost.hpp"
#include "emit/flow_writer.hpp"
#include "emit/out_files.hpp"

#include "mips/asm/assembler.hpp"
#include "nue_legacy/n64/n64.hpp"
#include "nue_legacy/ps1/ps1.hpp"
#include "nue_legacy/ps2/ps2.hpp"
#include "nue_legacy/psp/psp.hpp"
#include "nue_test.h"

#include <chrono>
#include <cstdio>
#include <filesystem>
#include <memory>
#include <set>

using namespace nue::legacy::mips;
using namespace nue::legacy::mips::recomp;
using namespace nue::legacy::mips::test;
namespace fs = std::filesystem;

// One function for each symbol of the program, with the labels given.
static Analysis by_symbols(const Program& p, const std::set<uint32_t>& labels = {}) {
    Analysis a;
    for (const ProgramSymbol& s : p.symbols) {
        GuestFunction f;
        f.section = s.section;
        f.address = p.sections[s.section].address + s.offset;
        f.size = s.size;
        f.name = s.name.compare(0, 4, "sub_") ? s.name : "";
        for (const uint32_t l : labels) if (l - f.address < f.size) f.labels.insert(l);
        a.by_address[f.address].push_back(a.functions.size());
        a.functions.push_back(f);
    }
    return a;
}
static std::string text_of(const Program& p, const Config& c, const Analysis& a, size_t function = 0, Problems* problems = nullptr, std::vector<uint32_t>* early = nullptr) {
    Problems own;
    const Layout layout(p, c, a);
    FunctionWriter writer(layout, function, problems ? *problems : own);
    std::string s = writer.write();
    if (early) *early = writer.early_loads();
    if (!problems) CHECK(own.list().empty());
    return s;
}
static bool has(const std::string& text, const std::string& part) {
    if (text.find(part) != std::string::npos) return true;
    std::printf("  no \"%s\" in:\n%s\n", part.c_str(), text.c_str());
    return false;
}
static unsigned times(const std::string& text, const std::string& part) {
    unsigned n = 0;
    for (size_t at = text.find(part); at != std::string::npos; at = text.find(part, at + 1)) ++n;
    return n;
}

TEST_CASE(names) {
    CHECK(identifier("", "player_update") == "player_update");
    CHECK(identifier("", "main") == "main_guest");
    CHECK(identifier("", "memcpy") == "memcpy_guest");
    CHECK(identifier("", "class") == "class_guest");
    CHECK(identifier("", "_start") == "_start_guest");
    CHECK(identifier("a_", "main") == "a_main");
    CHECK(identifier("a_", "module") == "a_module_guest");     // what the module's own record is called
    CHECK(identifier("", "Foo::bar(int)") == "Foo__bar_int_");
    CHECK(identifier("", "3dfx") == "f_3dfx");
    CHECK(identifier("", "") == "");

    // Two sections at one address, and two static functions of one name in one section
    Program p;
    p.profile = Profile::r3000a;
    p.sections.resize(3);
    p.sections[0].name = ".text";
    p.sections[1].name = "ovl a";
    p.sections[2].name = "ovl b";
    for (ProgramSection& s : p.sections) { s.address = 0x80020000; s.size = 0x100; s.bytes.resize(0x100); s.code = true; }
    Analysis a;
    const auto add = [&](uint32_t section, uint32_t address, const char* name) { GuestFunction f; f.section = section; f.address = address; f.size = 8; f.name = name; a.functions.push_back(f); };
    add(1, 0x80020000, "");
    add(1, 0x80020010, "init");
    add(1, 0x80020020, "init");
    add(1, 0x80020030, "alone");
    add(2, 0x80020000, "");
    add(2, 0x80020040, "");
    const std::vector<std::string> n = function_names(p, Config(), a);
    CHECK_STR(n[0].c_str(), "sub_80020000_ovl_a");
    CHECK_STR(n[1].c_str(), "init_ovl_a_1_80020010");
    CHECK_STR(n[2].c_str(), "init_ovl_a_1_80020020");
    CHECK_STR(n[3].c_str(), "alone");
    CHECK_STR(n[4].c_str(), "sub_80020000_ovl_b");
    CHECK_STR(n[5].c_str(), "sub_80020040");
    CHECK(std::set<std::string>(n.begin(), n.end()).size() == n.size());
}

// The table of flow_ranges.cpp and the consoles' own test say the same: where it says memory no device is, where it says device one is.
template <class Memory> static void check_map(Profile profile) {
    unsigned devices = 0, memory = 0;
    const auto look = [&](uint32_t address) {
        const Place place = place_of(profile, address);
        if (place == Place::device) { ++devices; CHECK(Memory::is_device(address)); }
        if (place == Place::memory) { ++memory; CHECK(!Memory::is_device(address)); }
        if (Memory::is_device(address)) CHECK(place == Place::device);
    };
    for (uint64_t address = 0; address < 0x100000000ull; address += 0x800) { look(uint32_t(address)); look(uint32_t(address + 0x7FC)); }
    CHECK(memory > 1000);
    CHECK((devices > 0) == Memory::has_devices);
}
TEST_CASE(the_map_of_each_console) {
    check_map<nue::legacy::ps1::Memory>(Profile::r3000a);
    check_map<nue::legacy::ps2::EeMemory>(Profile::r5900);
    check_map<nue::legacy::ps2::IopMemory>(Profile::iop);
    check_map<nue::legacy::n64::Memory>(Profile::vr4300);
    CHECK(place_of(Profile::allegrex, 0x08804000) == Place::anywhere && !nue::legacy::psp::Memory::has_devices);
    CHECK(place_of(Profile::r3000a, 0x1F801070) == Place::device);
    CHECK(place_of(Profile::r3000a, 0x80010000) == Place::memory);
    CHECK(place_of(Profile::r3000a, 0x1F800000) == Place::memory);       // the scratchpad, just below the registers
    CHECK(place_of(Profile::r5900, 0x70000000) == Place::memory);
    CHECK(place_of(Profile::vr4300, 0xA4500004) == Place::device);
}

TEST_CASE(costs) {
    CHECK_EQ(cycles(decode(Profile::r3000a, 0, 0x27BDFFE8)), 1u);
    CHECK_EQ(cycles(decode(Profile::r3000a, 0, 0x0085001A)), 36u);       // div a0, a1
    CHECK_EQ(cycles(decode(Profile::vr4300, 0, 0x0085001E)), 69u);       // ddiv
    CHECK_EQ(cycles(decode(Profile::vr4300, 0, 0x00850018)), 5u);        // mult
    CHECK_EQ(cycles(decode(Profile::r5900, 0, 0x7085001A)), 37u);        // div1
}

TEST_CASE(constants) {
    Constants c;
    const auto run = [&](uint32_t word, bool moved = false) { c.after(decode(Profile::r3000a, 0, word), moved); };
    using Kind = Constants::Kind;
    run(0x3C081F80);                                                     // lui t0, 0x1F80
    CHECK(c.of(8).kind == Kind::number && c.of(8).value == 0x1F800000);
    run(0x25091810);                                                     // addiu t1, t0, 0x1810
    CHECK(c.of(9).kind == Kind::number && c.of(9).value == 0x1F801810);
    run(0x01205021);                                                     // addu t2, t1, zero
    CHECK(c.of(10).kind == Kind::number && c.of(10).value == 0x1F801810);
    run(0x8D290000);                                                     // lw t1, 0(t1)
    CHECK(c.of(9).kind == Kind::unknown);
    CHECK(c.of(10).kind == Kind::number);
    run(0x3C0B0000, true);                                               // lui t3, %hi(something that can be anywhere)
    CHECK(c.of(11).kind == Kind::section);
    run(0x0000000C);                                                     // syscall: the host may change any register
    CHECK(c.of(10).kind == Kind::unknown && c.of(11).kind == Kind::unknown);
    CHECK(c.of(0).kind == Kind::number && c.of(0).value == 0);
    c.after(decode(Profile::vr4300, 0, 0x3C081F80), false);              // lui t0, 0x1F80
    c.after(decode(Profile::vr4300, 0, 0xE0880000), false);              // sc t0, 0(a0): t0 says whether it stored
    CHECK(c.of(8).kind == Kind::unknown);
}

// The shape that recomp.h describes, word for word.
TEST_CASE(the_text_of_a_function) {
    Assembler a(0x80012340);
    a.function("sub_80012340");
    a.addiu(sp, sp, -24);
    a.sw(ra, 20, sp);
    a.jal(0x80014000);
    a.move(a0, s0);
    a.lw(ra, 20, sp);
    a.nop();
    a.jr(ra);
    a.addiu(sp, sp, 24);
    Program p = a.program(Profile::r3000a, "text");
    Config c;
    c.checked_returns = true;
    std::string s = text_of(p, c, by_symbols(p, {0x80012350}));
    CHECK(has(s, "MIPS_WEAK_FUNC(sub_80012340) { MIPS_LEAVE_TO(sub_80012340_original) }\nMIPS_FUNC(sub_80012340_original) {\n    MIPS_ENTER(0x80012340)\n"));
    CHECK(has(s, "    set32(ctx.r[29], lo32(ctx.r[29]) + 0xFFFFFFE8u);"));
    CHECK(has(s, "// 80012340: addiu"));
    CHECK(has(s, "    MIPS_RAM_STORE_U32(lo32(ctx.r[29]) + 0x14u, lo32(ctx.r[31]));"));
    CHECK(has(s, "    set32(ctx.r[31], 0x80012350u);\n    set32(ctx.r[4], lo32(ctx.r[16]));"));     // the link, then the slot
    CHECK(has(s, "    MIPS_CALL_INDIRECT(0x80014000u, 0x80012350u)\nloc_80012350:\n"));             // nothing is known at that address
    CHECK(has(s, "    MIPS_RETURN(lo32(ctx.r[31]))\n    MIPS_RESUME_AT(80012340)\n    MIPS_RESUME_CASE(80012350)\n    MIPS_RESUME_END\n}\n"));
    CHECK_EQ(times(s, "spent_"), 0u);

    // Without checked returns nobody comes back by a label; with checkpoints the time is handed over.
    c.checked_returns = false;
    c.checkpoints = true;
    s = text_of(p, c, by_symbols(p));
    CHECK_EQ(times(s, "RESUME"), 0u);
    CHECK_EQ(times(s, "MIPS_ENTER"), 0u);
    CHECK(has(s, "    int64_t spent_ = 0;\n    MIPS_CHECKPOINT(0x80012340u, 0)\n    spent_ += 4;\n"));
    CHECK(has(s, "    { MIPS_SPEND() MIPS_CALL_INDIRECT(0x80014000u, 0x80012350u) }\n    spent_ += 4;\n"));
    CHECK(has(s, "    { MIPS_SPEND() MIPS_RETURN(lo32(ctx.r[31])) }\n"));
}

TEST_CASE(places_of_loads) {
    Assembler a(0x80010000);
    a.function("sub_80010000");
    a.lui(t0, 0x1F80);
    a.lw(v0, 0x1070, t0);                                                // a device
    a.lui(t1, 0x8002);
    a.lw(v0, 0x10, t1);                                                  // memory
    a.lw(v0, 0, a0);                                                     // anything
    const uint32_t forced = a.here();
    a.lw(v0, 4, a0);                                                     // a device, says the configuration
    a.lw(v0, 8, sp);
    a.jr(ra);
    a.nop();
    const Program p = a.program(Profile::r3000a, "places");
    Config c;
    c.device_accesses.insert(forced);
    const std::string s = text_of(p, c, by_symbols(p));
    CHECK(has(s, "MIPS_DEVICE_LOAD(uint32_t, lo32(ctx.r[8]) + 0x1070u)"));
    CHECK(has(s, "MIPS_RAM_LOAD_U32(lo32(ctx.r[9]) + 0x10u)"));
    CHECK(has(s, "MIPS_LOAD_U32(lo32(ctx.r[4]))"));
    CHECK(has(s, "MIPS_DEVICE_LOAD(uint32_t, lo32(ctx.r[4]) + 0x4u)"));
    CHECK(has(s, "MIPS_RAM_LOAD_U32(lo32(ctx.r[29]) + 0x8u)"));
}

TEST_CASE(sections_that_move) {
    Assembler a(0x1000);
    auto word = a.label();
    a.function("sub_00001000");
    a.la(t0, word);
    a.lui_high(t1, word);
    a.lw_low(v0, word, t1);
    a.jr(ra);
    a.nop();
    a.end_function();
    a.bind(word);
    a.word(5);
    Program p = a.program(Profile::allegrex, "moving");
    p.sections[0].relocatable = true;
    Config c;
    c.prefix = "m_";
    const Analysis analysis = by_symbols(p);
    const std::string s = text_of(p, c, analysis);
    CHECK(has(s, "set32(ctx.r[8], MIPS_HIGH16(MIPS_SECTION_ADDRESS(m_placed, 0, 0x18)) << 16);"));
    CHECK(has(s, "set32(ctx.r[8], lo32(ctx.r[8]) + MIPS_LOW16(MIPS_SECTION_ADDRESS(m_placed, 0, 0x18)));"));
    CHECK(has(s, "set32(ctx.r[2], MIPS_RAM_LOAD_U32(lo32(ctx.r[9]) + MIPS_LOW16(MIPS_SECTION_ADDRESS(m_placed, 0, 0x18))));"));

    const Layout layout(p, c, analysis);
    CHECK_EQ(layout.sections().size(), size_t(1));
    CHECK_EQ(layout.sections()[0].relocated.size(), size_t(4));          // la is two instructions
    const std::string m = module_text(layout);
    CHECK(has(m, "uint32_t m_placed[1] = {0x00001000};"));
    CHECK(has(m, "&m_placed[0], relocated_0_, 4}"));
    std::string error;
    c.checked_returns = true;
    CHECK(!suits(c, p, &error));
    CHECK(has(error, "can be loaded anywhere"));
    p.sections[0].relocatable = false;
    CHECK(suits(c, p, &error));
    CHECK(has(text_of(p, c, analysis), "set32(ctx.r[8], 0u);"));         // the half that is in the instruction: the address is 0x1018
    p.profile = Profile::rsp;
    CHECK(!suits(c, p, &error));
    p.profile = Profile::allegrex;
    c.prefix = "not a name";
    CHECK(!suits(c, p, &error));
}

TEST_CASE(loads_before_an_unknown_target) {
    Assembler a(0x80010000);
    a.function("sub_80010000");
    a.jr(a1);
    a.lw(t0, 0, a0);
    auto reader = a.label();
    a.function("sub_80010008");
    a.jal(reader);
    a.lw(t0, 0, a0);                                                     // the first instruction there reads t0
    a.jal(reader);
    a.lw(t1, 0, a0);                                                     // and does not read t1
    a.jr(ra);
    a.nop();
    a.function("reader");
    a.bind(reader);
    a.addu(v0, t0, t0);
    a.jr(ra);
    a.nop();
    const Program p = a.program(Profile::r3000a, "early");
    std::vector<uint32_t> early;
    text_of(p, Config(), by_symbols(p), 0, nullptr, &early);
    CHECK(early == std::vector<uint32_t>{0x80010004});
    text_of(p, Config(), by_symbols(p), 1, nullptr, &early);
    CHECK(early == std::vector<uint32_t>{0x8001000C});
    text_of(p, Config(), by_symbols(p), 2, nullptr, &early);
    CHECK(early.empty());
}

TEST_CASE(problems) {
    Assembler a(0x80010000);
    a.function("sub_80010000");
    a.word(0xFFFFFFFF);
    a.jal(0x80010008);                                                   // the middle of this very function's neighbour
    a.nop();
    a.jr(ra);
    a.nop();
    a.function("sub_80010014");
    a.addu(v0, a0, a1);
    a.j(0x80010004);
    a.nop();
    const Program p = a.program(Profile::r3000a, "problems");
    Problems found;
    Config c;
    text_of(p, c, by_symbols(p), 0, &found);
    CHECK_EQ(found.list().size(), size_t(1));
    CHECK_EQ(found.list()[0].address, 0x80010000u);
    text_of(p, c, by_symbols(p), 1, &found);                             // a jump into the middle of a function, in code that cannot be entered there
    CHECK_EQ(found.list().size(), size_t(2));
    CHECK_EQ(found.list()[1].address, 0x80010018u);
    text_of(p, c, by_symbols(p), 1, &found);                             // the same again is no news
    CHECK_EQ(found.list().size(), size_t(2));
    c.allow_unresolved = true;
    Problems again;
    CHECK(has(text_of(p, c, by_symbols(p), 0, &again), "MIPS_UNIMPLEMENTED(0x80010000u, \"a word that is no instruction\");"));
}

struct Folder {                                                          // of this run alone, taken away at the end
    Folder() : path(fs::temp_directory_path() / ("nue_tool_emit_" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()))) { fs::create_directories(path); }
    ~Folder() { std::error_code ignored; fs::remove_all(path, ignored); }
    fs::path path;
};
static std::string contents(const fs::path& path) {
    std::string s;
    if (std::FILE* f = std::fopen(path.string().c_str(), "rb")) {
        char part[4096];
        while (const size_t n = std::fread(part, 1, sizeof part, f)) s.append(part, n);
        std::fclose(f);
    }
    return s;
}

TEST_CASE(files) {
    const Folder folder;
    Assembler a(0x80010000);
    for (int k = 0; k < 6; ++k) {
        char name[16];
        std::snprintf(name, sizeof name, "part_%d", k);
        a.function(name);
        a.jr(a1);
        a.lw(t0, 4 * k, a0);
    }
    Program p = a.program(Profile::r3000a, "files \"quoted\"");
    p.imports.push_back({"lib", "f", 3, 0x80000200});
    Config c;
    c.output = (folder.path / "new" / "generated").string();
    c.name = "files";
    c.files = 3;
    c.runtime_header = "some/header.h";
    c.analysis = (folder.path / "analysis.toml").string();
    CHECK(write_file(c.analysis, "[main]\nfunctions = []\n"));
    Problems problems;
    CHECK(write_output(p, c, by_symbols(p), problems));
    CHECK(problems.list().empty());
    const fs::path out(c.output);
    const std::string header = contents(out / "files.h"), module = contents(out / "files.module.cpp");
    CHECK(has(header, "#define MIPS_CONTEXT ::nue::legacy::mips::R3000Context\n"));
    CHECK(has(header, "#include \"some/header.h\"\n#include \"nue_legacy/mips/recomp.h\"\n#include \"nue_legacy/mips/ops/integer.hpp\"\n"));
    CHECK(has(header, "MIPS_DECLARE(part_3) MIPS_DECLARE(part_3_original)"));
    CHECK(has(module, "\"files \\\"quoted\\\"\""));
    CHECK(has(module, "    {0x18, 0x8, ::part_3},\n"));
    CHECK(has(module, "{\"lib\", \"f\", 0x3, 0x80000200}"));
    for (int k = 0; k < 6; ++k) {                                        // two of them in each file, by address
        char name[24];
        std::snprintf(name, sizeof name, "MIPS_FUNC(part_%d", k);
        CHECK_EQ(times(contents(out / ("files." + std::to_string(k / 2) + ".cpp")), name), 1u);
    }
    CHECK(!fs::exists(out / "files.3.cpp"));
    CHECK(has(contents(c.analysis), "[main]\nfunctions = []\n"));
    CHECK(has(contents(c.analysis), "# early_loads = [0x80010004, 0x8001000C, 0x80010014, 0x8001001C, 0x80010024, 0x8001002C]"));

    // Written again: what did not change keeps its date, so that nothing is compiled for it.
    const auto old = fs::last_write_time(out / "files.h") - std::chrono::hours(1);
    for (const char* name : {"files.h", "files.module.cpp", "files.0.cpp", "files.1.cpp", "files.2.cpp"}) fs::last_write_time(out / name, old);
    c.analysis.clear();
    p.sections[0].bytes[4 + 8 * 5] = 0x20;                               // the last load gets another offset
    CHECK(write_output(p, c, by_symbols(p), problems));
    CHECK(fs::last_write_time(out / "files.h") == old);
    CHECK(fs::last_write_time(out / "files.0.cpp") == old);
    CHECK(fs::last_write_time(out / "files.1.cpp") == old);
    CHECK(fs::last_write_time(out / "files.2.cpp") != old);
    CHECK(fs::last_write_time(out / "files.module.cpp") != old);         // the hash of the section

    // A place where nothing can be written is an error, not a silence.
    c.output = (out / "files.h" / "inside_a_file").string();
    CHECK(!write_output(p, c, by_symbols(p), problems));
}

TEST_CASE(rounding_is_a_side_effect) {
    Assembler a(0x1000, true);
    a.function("sub_00001000");
    a.jr(ra);
    a.nop();
    Program p = a.program(Profile::vr4300, "fenv");
    const Config c;
    const Analysis analysis = by_symbols(p);
    CHECK(has(code_text(Layout(p, c, analysis), ""), "#pragma STDC FENV_ACCESS ON"));
    p.profile = Profile::allegrex;
    CHECK(has(code_text(Layout(p, c, analysis), ""), "#pragma STDC FENV_ACCESS ON"));
    p.profile = Profile::r5900;
    CHECK_EQ(times(code_text(Layout(p, c, analysis), ""), "FENV_ACCESS"), 0u);
}

TEST_MAIN_BEGIN
RUN(names);
RUN(the_map_of_each_console);
RUN(costs);
RUN(constants);
RUN(the_text_of_a_function);
RUN(places_of_loads);
RUN(sections_that_move);
RUN(loads_before_an_unknown_target);
RUN(problems);
RUN(files);
RUN(rounding_is_a_side_effect);
TEST_MAIN_END
