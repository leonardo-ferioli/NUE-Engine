// The files of the output, on analyses written by hand: which there are, what the tables say about every address, hooks and names, the report, and that a second run leaves alone what is the same and takes away what
// is no longer there.
#include "emit/files.hpp"
#include "emit/output.hpp"
#include "emit_bench.hpp"
#include "nue_legacy/sm83/program.hpp"
#include "nue_test.h"

#include <cstdlib>

using namespace nue::legacy::sm83;
using namespace nue::legacy::sm83::recomp;
using namespace nue::legacy::sm83::test;

static const char* const kSource = R"(
@0:0100
JP main
@0:0150
main:
CALL 4000
LD HL,C000
JP HL
@1:4000
LD A,02
LD (2000),A
RET
@1:4210
INC A
RET
@3:4000
RET
)";

static Bench bench() {
    Bench b(kSource);
    b.code(at(0, 0x0100));
    b.code(at(1, 0x4000), "Bank.one");
    b.code(at(1, 0x4210), "Bank-one");
    b.code(at(3, 0x4000), "switch");
    b.code(at(1, 0x0210));                                         // bank 1 at 0000
    b.analysis.unresolved = {{at(0, 0x0156), "HL comes out of a table"}, {at(0, 0x0150), "no bank is known"}};
    b.analysis.tables.push_back({at(1, 0x4300), 12});
    return b;
}
static Output output(const Bench& b, std::set<Location> hooked = {}) { return {b.config, b.analysis, hooked, split(b.analysis, b.config.prefix, hooked)}; }

// The numbers of one page as the text has them.
static std::vector<unsigned> page(const std::string& text, const std::string& name) {
    std::vector<unsigned> numbers;
    const std::string head = "const uint16_t " + name + "[256] = {";
    size_t at = text.find(head);
    if (at == std::string::npos) return numbers;
    const char* p = text.c_str() + at + head.size();
    while (numbers.size() < 257) {
        while (*p == ' ' || *p == '\n' || *p == ',') ++p;
        if (*p < '0' || *p > '9') break;
        char* end = nullptr;
        numbers.push_back(unsigned(std::strtoul(p, &end, 10)));
        p = end;
    }
    return numbers;
}

TEST_CASE(tables) {
    Bench b = bench();
    b.config.prefix = "x_";
    const Output o = output(b);
    // By window, bank and address. The code of bank 1 lies 0x20A bytes apart.
    CHECK_EQ(o.runs.size(), size_t(6));                            // 0100, 0150, bank 1 at 0210, 4000, 4210, bank 3
    const std::string text = program_text(o, {});
    CHECK(holds(text, "\n    nullptr,\n    x_sm83_b000_0100, x_sm83_b000_0150, x_sm83_w001_0210, x_sm83_b001_4000, x_sm83_b001_4210, x_sm83_b003_4000,\n};"));
    CHECK_EQ(count(text, "const uint16_t page_"), 5u);             // 0100 to 01FF has two functions
    const std::vector<unsigned> first = page(text, "page_w0_b000_01");
    CHECK_EQ(first.size(), size_t(256));
    for (size_t n = 0; n < first.size(); ++n) CHECK_EQ(first[n], n == 0x00 ? 1u : n == 0x50 || n == 0x53 || n == 0x56 ? 2u : 0u);
    const std::vector<unsigned> second = page(text, "page_w1_b001_40");
    CHECK_EQ(second.size(), size_t(256));
    for (size_t n = 0; n < second.size(); ++n) CHECK_EQ(second[n], n == 0 || n == 2 || n == 5 ? 4u : 0u);
    CHECK(holds(text, "const uint16_t* const view_w0_b000[64] = {\n    nullptr, page_w0_b000_01, nullptr,"));
    CHECK(holds(text, "const uint16_t* const* const views[2 * kBanks] = {\n    view_w0_b000, view_w0_b001, nullptr,"));
    CHECK_EQ(count(text, "view_w"), 8u);                           // four, each defined and named
    const size_t views = text.find("views[2 * kBanks] = {");
    CHECK_EQ(count(text.substr(views, text.find("};", views) - views), ","), 516u);                          // up to bank 3 in the second window
    char identity[80];
    std::snprintf(identity, sizeof identity, "{65536u, 0x%016llXull},", static_cast<unsigned long long>(rom_hash(b.config.rom.data(), b.config.rom.size())));
    CHECK(holds(text, identity));
    CHECK(holds(text, "const Program x_program = {\n    1,"));
    CHECK(holds(text, "views, functions, nullptr, 0\n};"));
    CHECK(holds(program_text(o, {"", 3}), "views, functions, x_ram_blocks, 3\n};"));
}

TEST_CASE(names_and_hooks) {
    Bench b = bench();
    b.config.hooks = {{at(1, 0x4210), "port_one"}, {at(0, 0x0153), "port_two"}, {at(2, 0x4000), "port_one"}};
    const std::set<Location> hooked = {at(1, 0x4210), at(0, 0x0153), at(2, 0x4000)};
    const Output o = output(b, hooked);
    CHECK_EQ(o.runs.size(), size_t(7));                            // 0153 begins a function now
    const std::string header = header_text(o);
    CHECK(holds(header, "extern const ::nue::legacy::sm83::Program program;\n"));
    CHECK(holds(header, "\nvoid sm83_b000_0153(::nue::legacy::sm83::Context& c);"));
    CHECK_EQ(count(header, "void port_one(::nue::legacy::sm83::Context& c);\n"), 1u);
    CHECK_EQ(count(header, "void port_two("), 1u);
    CHECK(holds(header, "namespace names {\n"));
    CHECK(holds(header, "Function& Bank_one = sm83_b001_4000;"));
    CHECK(holds(header, "Function& Bank_one_01_4210 = sm83_b001_4210;"));
    CHECK(holds(header, "Function& switch_ = sm83_b003_4000;"));
    CHECK(cpp_name("Func.loop@1") == "Func_loop_1" && cpp_name("1up") == "f_1up" && cpp_name("") == "f_");

    const std::string text = program_text(o, {});
    CHECK(holds(text, "sm83_b003_4000,\n    port_two, port_one,\n};"));          // 8 and 9, in the order of the places
    const std::vector<unsigned> first = page(text, "page_w0_b000_01"), third = page(text, "page_w1_b001_42"), other = page(text, "page_w1_b002_40");
    CHECK(first.size() == 256 && first[0x50] == 2 && first[0x53] == 8 && first[0x56] == 3);
    CHECK(third.size() == 256 && third[0x10] == 9 && third[0x11] == 6);
    CHECK(other.size() == 256 && other[0] == 9 && other[1] == 0);  // a bank that nobody found code in
}

TEST_CASE(files) {
    const Folder f("files");
    Bench b = bench();
    b.config.output = f.at("out/deep");
    CHECK(write_output(b.config, b.analysis, b.problems));
    CHECK(b.problems.list().empty());
    for (const char* name : {"bench.h", "bench.bank_000.cpp", "bench.bank_001.cpp", "bench.bank_003.cpp", "bench.ram.cpp", "bench.program.cpp", "bench.report.txt"}) {
        CHECK(f.has(std::string("out/deep/") + name));
        CHECK(f.read(std::string("out/deep/") + name).compare(0, std::string(kWritten).size(), kWritten) == 0);
    }
    CHECK(!f.has("out/deep/bench.bank_002.cpp"));
    const std::string one = f.read("out/deep/bench.bank_001.cpp");
    CHECK(holds(one, "#include \"bench.h\"\n#include \"nue_legacy/sm83/recomp.h\"\n"));
    CHECK(holds(one, "void sm83_w001_0210(Context& c) {") && holds(one, "void sm83_b001_4000(Context& c) {") && holds(one, "void sm83_b001_4210(Context& c) {"));
    CHECK_EQ(count(one, "void sm83_"), 3u);

    // Again, with less code: what is the same keeps its time, the file of bank 3 goes, and files that are not the tool's stay.
    const auto old = std::filesystem::file_time_type::clock::now() - std::chrono::hours(5);
    for (const char* name : {"bench.bank_000.cpp", "bench.program.cpp"}) std::filesystem::last_write_time(f.path / "out/deep" / name, old);
    f.write("out/deep/bench.bank_004.cpp", "// somebody else's\n");
    f.write("out/deep/other.bank_003.cpp", kWritten);
    b.analysis.code.erase(at(3, 0x4000));
    CHECK(write_output(b.config, b.analysis, b.problems));
    const auto age = [&](const char* name) { return std::filesystem::file_time_type::clock::now() - std::filesystem::last_write_time(f.path / "out/deep" / name); };
    CHECK(age("bench.bank_000.cpp") > std::chrono::hours(4));
    CHECK(age("bench.program.cpp") < std::chrono::hours(4));
    CHECK(!f.has("out/deep/bench.bank_003.cpp"));
    CHECK(f.has("out/deep/bench.bank_004.cpp") && f.has("out/deep/other.bank_003.cpp"));

    // Nothing at all is a program too.
    Bench none("@0:0100\nRET\n", 2);
    none.config.output = f.at("none");
    none.config.name = "none";
    CHECK(write_output(none.config, none.analysis, none.problems));
    CHECK(holds(f.read("none/none.program.cpp"), "Function* const functions[] = {\n    nullptr,\n};"));

    // A folder that cannot be made: a file has its name.
    f.write("taken", "");
    none.config.output = f.at("taken");
    CHECK(!write_output(none.config, none.analysis, none.problems));
}

TEST_CASE(hooks_that_are_wrong) {
    const Folder f("hooks");
    Bench b = bench();
    b.config.output = f.at("out");
    b.config.hooks = {{at(0, 0x0150), "good"}, {at(1, 0x4001), "between"}, {at(4, 0x4000), "outside"}};
    CHECK(write_output(b.config, b.analysis, b.problems));
    CHECK_EQ(b.problems.list().size(), size_t(2));
    if (b.problems.list().size() != 2) return;
    CHECK(b.problems.list()[0].where == at(1, 0x4001) && holds(b.problems.list()[0].text, "no instruction was found where the hook between is"));
    CHECK(b.problems.list()[1].where == at(4, 0x4000) && holds(b.problems.list()[1].text, "outside is outside of the ROM"));
    CHECK(holds(f.read("out/bench.program.cpp"), "good, between,\n};"));
}

TEST_CASE(report) {
    Bench b = bench();
    b.analysis.code[at(1, 0x7FFE)] = {isa::decode(0x7FFE, b.config.rom.data()), Found::jump};
    const uint8_t jump[3] = {0xC3, 0x00, 0x40};
    b.analysis.code[at(0, 0x3FFE)] = {isa::decode(0x3FFE, jump), Found::pointer};
    b.config.hooks = {{at(1, 0x4000), "port"}};
    const std::string text = report_text(output(b, {at(1, 0x4000)}), {});
    CHECK(holds(text, "ROM: 65536 bytes, hash "));
    CHECK(holds(text, "Translated: 13 instructions in 7 functions\n"));
    CHECK(holds(text, "  bank 01 at 0000: 2 instructions, 2 bytes, 1 functions\n"));
    CHECK(holds(text, "  bank 01 at 4000: 6 instructions, 9 bytes, 3 functions\n"));
    CHECK(holds(text, "  from the configuration                   9\n"));
    CHECK(holds(text, "  a jump                                   4\n"));
    CHECK(holds(text, "Tables of addresses: 1\n  01:4300  12 entries\n"));
    CHECK(holds(text, "Hooks\n  01:4000  port\n"));
    CHECK(holds(text, "  00:3FFE  JP 4000\n"));
    CHECK(holds(text, "Left to the run loop: 2 places\n  00:0156  JP HL: HL comes out of a table\n            [[jump_table]] with bank, address and entries"));
    CHECK(holds(text, "  00:0150  CALL 4000: no bank is known\n            [[entry]] address = 0x4000, with the bank that is shown then\n"));
}

TEST_MAIN_BEGIN
RUN(tables);
RUN(names_and_hooks);
RUN(files);
RUN(hooks_that_are_wrong);
RUN(report);
TEST_MAIN_END
