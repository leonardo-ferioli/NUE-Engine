// `traces` of the configuration: files become entries and code in memory, several of them together; a file that is not there or is no trace is an error that says where.
#include "emit_bench.hpp"
#include "emit_support.hpp"
#include "nue_test.h"

using namespace nue::legacy::sm83;
using namespace nue::legacy::sm83::recomp;
using namespace nue::legacy::sm83::test;

TEST_CASE(entries_and_code) {
    const Folder f("traces");
    f.write("game.gb", std::string(0x10000, '\0'));
    f.write("one.trace", "01:4A20\n03:0150\nram C000 3E 05 C9\nram FF80 C3 00 40\n");
    f.write("two.trace", "01:4A20\n00:0200\nram C000 3E 07 C9\nram C500 *\n");
    f.write("test.toml", "[main]\nrom = \"game.gb\"\ntraces = [\"one.trace\", \"two.trace\"]\n[[entry]]\naddress = 0x0300\n[[ram_code]]\naddress = 0xC800\nsize = 2\nrom_address = 0x0400\n");
    Config c;
    std::string error;
    CHECK(read_config(f.at("test.toml"), &c, &error));
    CHECK_STR(error.c_str(), "");
    CHECK_EQ(c.entries.size(), size_t(4));
    if (c.entries.size() == 4) {
        CHECK(c.entries[0].where == at(0, 0x0300) && c.entries[0].from == EntryFrom::configured);
        CHECK(c.entries[1].where == at(0, 0x0200) && c.entries[1].from == EntryFrom::trace);
        CHECK(c.entries[2].where == at(1, 0x4A20) && c.entries[2].from == EntryFrom::trace);
        CHECK(c.entries[3].where == at(3, 0x0150) && c.entries[3].where.window == 0);              // bank 3 at 0000
    }
    CHECK_EQ(c.ram_code.size(), size_t(3));
    if (c.ram_code.size() == 3) {
        CHECK(c.ram_code[0].address == 0xC800);
        const RamCode &a = c.ram_code[1], &b = c.ram_code[2];
        CHECK(a.address == 0xC000 && a.bytes == (std::vector<uint8_t>{0x3E, 0x00, 0xC9}) && a.changes == std::set<uint16_t>{1} && a.wram_bank == 0);
        CHECK(b.address == 0xFF80 && b.bytes == (std::vector<uint8_t>{0xC3, 0x00, 0x40}) && b.changes.empty());
    }
}

TEST_CASE(what_it_refuses) {
    const Folder f("no_traces");
    f.write("game.gb", std::string(0x8000, '\0'));
    f.write("bad.trace", "00:0200\nsomething else\n");
    const auto refuses = [&](const char* traces, const char* message) {
        f.write("test.toml", std::string("[main]\nrom = \"game.gb\"\ntraces = ") + traces + "\n");
        Config c;
        std::string error;
        if (!read_config(f.at("test.toml"), &c, &error) && error.find(message) != std::string::npos) return true;
        std::printf("  \"%s\" does not say \"%s\"\n", error.c_str(), message);
        return false;
    };
    CHECK(refuses("[\"nothing.trace\"]", "cannot open the trace "));
    CHECK(refuses("[\"bad.trace\"]", "bad.trace: line 2: neither a place of the ROM"));
    CHECK(refuses("\"bad.trace\"", "`traces` in [main] is a list"));
}

TEST_MAIN_BEGIN
RUN(entries_and_code);
RUN(what_it_refuses);
TEST_MAIN_END
