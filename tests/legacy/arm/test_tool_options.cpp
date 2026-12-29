// The options file: every key arrives, and what is misspelt, of the wrong kind or too large is refused with the line it stands on.
#include "nue_test.h"
#include "tool/options.hpp"

#include <fstream>
#include <string>

using namespace nue::legacy::arm::tool;

static std::filesystem::path g_folder;
static std::string g_error;

static bool read(const std::string& text, Options& o) {
    const std::filesystem::path file = g_folder / "options.toml";
    std::ofstream(file, std::ios::binary) << text;
    g_error.clear();
    return read_options(file, o, &g_error);
}
// The two keys that have to be there are the first two lines, so that what is wrong begins in line 3.
static void refused(const std::string& text, const std::string& line, const std::string& what) {
    Options o;
    CHECK(!read("program = \"p\"\nout = \"c\"\n" + text, o));
    const bool good = g_error.find("options.toml:" + line + ": ") != std::string::npos && g_error.find(what) != std::string::npos;
    CHECK(good);
    if (!good) std::printf("  for\n%s\nit says: %s\n", text.c_str(), g_error.c_str());
}

TEST_CASE(every_key) {
    std::ofstream(g_folder / "misses.txt", std::ios::binary) << "# what a run missed\n\n08001235  behind a call\r\n  0x2000800\nDEAD\n";
    Options o;
    const bool good = read(R"(program = "guest"
out = "code"
files = 0
functions_per_file = 12
comments = false
allow_problems = true
entries = [0x08000101, 0x08000200]
entries_file = "misses.txt"
no_return = [0x08000300]
long_branches = [0x08000400]
landing_points = [0x08000500]
landings = "all"
safe_points = "blocks"
memory = "flat"
extents = true
check_returns = true
registers_as_locals = 4
vectors_as_locals = true
calls_change = "convention"
switch = [{ at = 0x08000600, targets = [0x08000610, 0x08000620] }]
[cycles]
arm_n = 3
thumb_s_08 = 2
io_ends_block = 2
[[function]]
address = 0x08000700
size = 0x20
[[function]]
address = 0x08000800
size = 4
[[data]]
address = 0x08000900
size = 16
)", o);
    CHECK(good);
    if (!good) { std::printf("  %s\n", g_error.c_str()); return; }
    CHECK(o.program == g_folder / "guest" && o.out == g_folder / "code" && o.entries_file == g_folder / "misses.txt");
    CHECK(o.files == 0 && o.functions_per_file == 12 && !o.comments && o.allow_problems && o.flat_memory && o.extents && o.check_returns);
    CHECK((o.entries == std::set<uint64_t>{0x08000101, 0x08000200, 0x08001235, 0x02000800, 0xDEAD}));
    CHECK((o.no_return == std::set<uint64_t>{0x08000300}) && (o.long_branches == std::set<uint64_t>{0x08000400}) && (o.landing_points == std::set<uint64_t>{0x08000500}));
    CHECK(o.landings == Landings::All && o.safe_points == SafePoints::Blocks);
    CHECK(o.locals.general == 4 && o.locals.vectors == Locals::kUsual && o.locals.convention && !o.registers_as_locals && !o.vectors_as_locals);
    CHECK((o.switches == std::map<uint64_t, std::vector<uint64_t>>{{0x08000600, {0x08000610, 0x08000620}}}));
    CHECK((o.cycles == std::map<std::string, uint32_t>{{"arm_n", 3}, {"thumb_s_08", 2}, {"io_ends_block", 2}}));
    CHECK((o.functions == std::map<uint64_t, uint64_t>{{0x08000700, 0x20}, {0x08000800, 4}}) && (o.data == std::map<uint64_t, uint64_t>{{0x08000900, 16}}));
    CHECK_EQ(o.given["memory"], 14u);
}
TEST_CASE(nothing_given) {
    Options o;
    CHECK(read("program = \"p\"\nout = \"c\"\n", o));
    CHECK(o.files == 1 && o.comments && !o.allow_problems && o.landings == Landings::Auto && o.safe_points == SafePoints::Loops && !o.flat_memory && !o.locals.general && !o.locals.vectors);
    Options words;
    CHECK(read("program = \"p\"\nout = \"c\"\nlandings = \"none\"\nsafe_points = \"none\"\nmemory = \"pages\"\nregisters_as_locals = false\ncalls_change = \"all\"\n", words));
    CHECK(words.landings == Landings::None && words.safe_points == SafePoints::None && !words.flat_memory && !words.locals.general && !words.locals.convention);
}
TEST_CASE(unknown_keys) {
    refused("comments = true\nland1ngs = \"all\"\n", "4", "unknown option land1ngs. Is it landings?");
    refused("registers_as_local = true\n", "3", "Is it registers_as_locals?");
    refused("\n\nzebra = 1\n", "5", "unknown option zebra");
    CHECK(g_error.find("Is it") == std::string::npos);
    refused("switch = [{ at = 16, target = [32] }]\n", "3", "at and targets, and no target");
    refused("[[function]]\naddress = 16\nsize = 4\nname = \"f\"\n", "6", "address and size, and no name");
    refused("[cycles]\narm_s = 1\narm_x = 2\n", "5", "without arm_x");
    refused("cycles = { multiply_08 = 2 }\n", "3", "without multiply_08");
}
TEST_CASE(wrong_kinds) {
    for (const char* const key : {"comments", "allow_problems", "extents", "check_returns"}) refused(std::string(key) + " = 1\n", "3", "it has to be true or false");
    for (const char* const key : {"entries", "no_return", "long_branches", "landing_points"}) {
        refused(std::string(key) + " = 16\n", "3", "a list of addresses");
        refused(std::string(key) + " = [\n16,\n-4]\n", "5", "an address");
        refused(std::string(key) + " = [\n16,\n\"0x20\"]\n", "5", "an address");
    }
    refused("files = -1\n", "3", "how many files");
    refused("files = \"2\"\n", "3", "how many files");
    refused("files = 0\nfunctions_per_file = 0\n", "4", "1 or more");
    refused("functions_per_file = 5\n", "3", "does nothing without files = 0");
    refused("entries_file = 3\n", "3", "a path");
    refused("landings = \"some\"\n", "3", "\"none\" or \"auto\" or \"all\"");
    refused("landings = true\n", "3", "\"none\" or \"auto\" or \"all\"");
    refused("safe_points = \"backedges\"\n", "3", "\"loops\"");
    refused("memory = \"paged\"\n", "3", "\"flat\" or \"pages\"");
    refused("registers_as_locals = 33\n", "3", "0 to 32");
    refused("vectors_as_locals = \"all\"\n", "3", "0 to 32");
    refused("registers_as_locals = true\ncalls_change = \"none\"\n", "4", "\"all\" or \"convention\"");
    refused("calls_change = \"convention\"\n", "3", "does nothing without registers_as_locals");
    refused("switch = 3\n", "3", "at and targets");
    refused("[[switch]]\nat = 16\n", "3", "at and targets");
    refused("[[switch]]\nat = 16\ntargets = []\n", "3", "at and targets");
    refused("[[switch]]\nat = 16\ntargets = [\n32,\n-1]\n", "7", "an address");
    refused("[[data]]\naddress = 16\n", "3", "address and size");
    refused("[[data]]\naddress = -16\nsize = 3\n", "3", "address and size");
    refused("function = 7\n", "3", "address and size");
    refused("cycles = 1\n", "3", "a table of costs");
    refused("[cycles]\narm_s = \"two\"\n", "4", "a table of numbers");
    refused("[cycles]\narm_s = -2\n", "4", "a table of numbers");
}
TEST_CASE(files_that_cannot_be_read) {
    Options o;
    g_error.clear();
    CHECK(!read_options(g_folder / "nowhere.toml", o, &g_error) && g_error.find("no such file") != std::string::npos);
    refused("comments = = true\n", "3", "");                                                        // no TOML at all
    refused("entries_file = \"nowhere.txt\"\n", "3", "cannot read");
    std::ofstream(g_folder / "bad.txt", std::ios::binary) << "8000\n# fine\nmain\n";
    refused("entries_file = \"bad.txt\"\n", "3", "bad.txt:3: a hexadecimal address");
    std::ofstream(g_folder / "bad.txt", std::ios::binary) << "8000;8004\n";
    refused("entries_file = \"bad.txt\"\n", "3", "bad.txt:1: a hexadecimal address");
    Options only_out, only_program;
    CHECK(!read("out = \"c\"\n", only_out) && g_error.find("program and out are needed") != std::string::npos);
    CHECK(!read("program = \"p\"\n", only_program));
}

TEST_MAIN_BEGIN
    g_folder = std::filesystem::temp_directory_path() / "nue_test_arm_tool_options";
    std::filesystem::remove_all(g_folder);
    std::filesystem::create_directories(g_folder);
    RUN(every_key);
    RUN(nothing_given);
    RUN(unknown_keys);
    RUN(wrong_kinds);
    RUN(files_that_cannot_be_read);
    std::filesystem::remove_all(g_folder);
TEST_MAIN_END
