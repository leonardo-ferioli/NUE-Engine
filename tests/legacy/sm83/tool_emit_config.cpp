// The configuration file: every table and key of it, symbol files, and every way in which it can be wrong. A file that says something which the tool does not understand is refused: silence would be a port with a
// routine missing.
#include "emit_bench.hpp"
#include "emit_support.hpp"
#include "nue_test.h"

using namespace nue::legacy::sm83;
using namespace nue::legacy::sm83::recomp;
using namespace nue::legacy::sm83::test;

static const std::string kMain = "[main]\nrom = \"game.gb\"\n";

struct Loaded { Config config; std::string error; bool good; };
static Loaded load(const Folder& f, const std::string& toml) {
    f.write("test.toml", toml);
    Loaded l;
    l.good = read_config(f.at("test.toml"), &l.config, &l.error);
    return l;
}
static bool refuses(const Folder& f, const std::string& toml, const std::string& message) {
    const Loaded l = load(f, toml);
    if (!l.good && l.error.find(message) != std::string::npos) return true;
    std::printf("  \"%s\" does not say \"%s\"\n", l.error.c_str(), message.c_str());
    return false;
}
static void rom(const Folder& f, const char* name, size_t bytes) {
    std::vector<uint8_t> b(bytes);
    for (size_t i = 0; i < bytes; ++i) b[i] = uint8_t(i * 7 + (i >> 8));
    CHECK(write_bytes(f.at(name), b));
}

TEST_CASE(everything) {
    const Folder f("config");
    rom(f, "game.gb", 0x10000);
    f.write("game.sym", "; made by a linker\n\n00:0150 Start\n01:4a20 Main.loop ; another word\n01:C000 wMemory\n00:FF80 hMemory\nnot a symbol\n12 Constant\n");
    const Loaded l = load(f, kMain + R"(output = "out"
name = "test"
prefix = "p_"
symbols = "game.sym"
analysis = "found.toml"
allow_unresolved = true

[[entry]]
bank = 1
address = 0x4A20
name = "main_loop"
[[entry]]
address = 0x0200
[[entry]]
bank = 2
address = 0x0150
window = 0
[[data]]
bank = 3
address = 0x4000
size = 0x4000
[[jump_table]]
bank = 1
address = 0x5000
entries = 12
[[jump_table]]
address = 0x0C12
entries = 2
target_bank = 0
[[inline_arguments]]
address = 0x0540
bytes = 3
[[hook]]
address = 0x1234
function = "my_draw_map"
[[ram_code]]
address = 0xFF80
size = 10
rom_bank = 1
rom_address = 0x4010
changes = [1, 5]
wram_bank = 2
)");
    CHECK_STR(l.error.c_str(), "");
    CHECK(l.good);
    if (!l.good) return;
    const Config& c = l.config;
    CHECK(c.name == "test" && c.prefix == "p_" && c.allow_unresolved && c.rom.size() == 0x10000);
    CHECK(c.rom_path == f.at("game.gb") && c.output == f.at("out") && c.analysis == f.at("found.toml"));          // from the folder of the file
    CHECK_EQ(c.entries.size(), size_t(5));
    if (c.entries.size() == 5) {
        CHECK(c.entries[0].where == at(1, 0x4A20) && c.entries[0].name == "main_loop" && c.entries[0].from == EntryFrom::configured);
        CHECK(c.entries[1].where == at(0, 0x0200) && c.entries[1].name.empty());
        CHECK(c.entries[2].where.window == 0 && c.entries[2].where.bank == 2 && c.entries[2].where.address == 0x0150);
        CHECK(c.entries[3].where == at(0, 0x0150) && c.entries[3].name == "Start" && c.entries[3].from == EntryFrom::symbol);
        CHECK(c.entries[4].where == at(1, 0x4A20) && c.entries[4].name == "Main.loop");
    }
    CHECK(c.data.size() == 1 && c.data[0].where == at(3, 0x4000) && c.data[0].size == 0x4000);
    CHECK(c.tables.size() == 2 && c.tables[0].where == at(1, 0x5000) && c.tables[0].entries == 12 && c.tables[0].target_bank == -1 && c.tables[1].target_bank == 0);
    CHECK(c.inline_arguments.size() == 1 && c.inline_arguments[0].routine == at(0, 0x0540) && c.inline_arguments[0].bytes == 3);
    CHECK(c.hooks.size() == 1 && c.hooks[0].where == at(0, 0x1234) && c.hooks[0].function == "my_draw_map");
    CHECK_EQ(c.ram_code.size(), size_t(1));
    if (c.ram_code.size() == 1) {
        const RamCode& r = c.ram_code[0];
        CHECK(r.address == 0xFF80 && r.wram_bank == 2 && r.changes == (std::set<uint16_t>{1, 5}));
        CHECK(r.bytes == std::vector<uint8_t>(c.rom.begin() + 0x4010, c.rom.begin() + 0x401A));
    }

    const Loaded least = load(f, kMain);
    CHECK(least.good && least.config.name == "game" && least.config.output == f.at("generated") && !least.config.allow_unresolved && least.config.entries.empty());
}

TEST_CASE(the_rom) {
    const Folder f("rom");
    rom(f, "game.gb", 0x9000);
    const Loaded l = load(f, kMain);
    CHECK(l.good && l.config.rom.size() == 0x10000);               // as a cartridge has it
    if (!l.good) return;
    CHECK(l.config.rom[0x8FFF] != 0xFF && l.config.rom[0x9000] == 0xFF && l.config.rom[0xFFFF] == 0xFF);
    const auto hash = [](const std::vector<uint8_t>& bytes) { char text[24]; std::snprintf(text, sizeof text, "%016llx", static_cast<unsigned long long>(rom_hash(bytes.data(), bytes.size()))); return std::string(text); };
    const std::string whole = hash(l.config.rom), file = hash(std::vector<uint8_t>(l.config.rom.begin(), l.config.rom.begin() + 0x9000));
    CHECK(whole != file);
    CHECK(load(f, kMain + "rom_hash = \"" + file + "\"\n").good);
    CHECK(load(f, kMain + "rom_hash = \"" + whole + "\"\n").good);
    CHECK(refuses(f, kMain + "rom_hash = \"0123456789abcdef\"\n", "game.gb is not the ROM that the configuration is for (" + file + ")"));

    rom(f, "game.gb", 0x14F);
    CHECK(refuses(f, kMain, "is too short for a cartridge"));
    rom(f, "game.gb", 0x150);
    CHECK(load(f, kMain).good);
    CHECK(refuses(f, "[main]\nrom = \"nothing.gb\"\n", "unable to load the ROM: cannot open "));
}

TEST_CASE(what_it_refuses) {
    const Folder f("refused");
    rom(f, "game.gb", 0x8000);
    CHECK(refuses(f, "[main\n", "cannot read the configuration"));
    CHECK(refuses(f, "", "[main] names no `rom`"));
    CHECK(refuses(f, kMain + "[mian]\n", "unknown key `mian` in the file"));
    CHECK(refuses(f, kMain + "romhash = \"\"\n", "unknown key `romhash` in [main]"));
    CHECK(refuses(f, kMain + "name = 5\n", "`name` is not a text"));
    CHECK(refuses(f, kMain + "name = \"a/b\"\n", "`name` in [main]"));
    CHECK(refuses(f, kMain + "prefix = \"1-\"\n", "`prefix` in [main]"));
    CHECK(refuses(f, kMain + "allow_unresolved = \"yes\"\n", "`allow_unresolved` in [main]"));
    CHECK(refuses(f, kMain + "symbols = \"nothing.sym\"\n", "cannot open "));
    CHECK(refuses(f, kMain + "[entry]\nbank = 1\naddress = 0x4000\n", "write [[entry]] with two brackets on each side"));
    CHECK(refuses(f, kMain + "[[entry]]\nadress = 0x0200\n", "unknown key `adress` in [[entry]]"));
    CHECK(refuses(f, kMain + "[[entry]]\nbank = 1\n", "[[entry]] needs `address`"));
    CHECK(refuses(f, kMain + "[[entry]]\naddress = 0x4000\n", "[[entry]] needs `bank`"));       // at 4000 no bank goes without saying
    CHECK(refuses(f, kMain + "[[entry]]\naddress = 0xC000\n", "`address` is not a number from 0x0 to 0x7FFF"));
    CHECK(refuses(f, kMain + "[[entry]]\naddress = \"0200\"\n", "`address` is not a number"));
    CHECK(refuses(f, kMain + "[[entry]]\naddress = 0x0200\nwindow = 1\n", "`window` is not where the address is"));
    CHECK(refuses(f, kMain + "[[data]]\naddress = 0x3FFF\nsize = 2\n", "`size` is not a number from 0x1 to 0x1"));
    CHECK(refuses(f, kMain + "[[jump_table]]\naddress = 0x0200\n", "[[jump_table]] needs `entries`"));
    CHECK(refuses(f, kMain + "[[inline_arguments]]\naddress = 0x0200\nbytes = 0\n", "`bytes` is not a number"));
    CHECK(refuses(f, kMain + "[[hook]]\naddress = 0x0200\nfunction = \"a-b\"\n", "is the name of a function in C++"));
    CHECK(refuses(f, kMain + "[[hook]]\naddress = 0x0200\nfunction = \"a\"\n[[hook]]\naddress = 0x0200\nfunction = \"b\"\n", "two [[hook]] at one address: a and b"));
    CHECK(refuses(f, kMain + "[[ram_code]]\naddress = 0xC000\nsize = 16\nrom_bank = 1\nrom_address = 0x7FF1\n", "a [[ram_code]] outside of the ROM"));
    CHECK(refuses(f, kMain + "[[ram_code]]\naddress = 0x4000\nsize = 16\nrom_address = 0x0200\n", "`address` is not a number from 0x8000 to 0xFFFF"));
    CHECK(refuses(f, kMain + "[[ram_code]]\naddress = 0xC000\nsize = 4\nrom_address = 0x0200\nchanges = [4]\n", "`changes` names a byte outside of the block"));
}

TEST_MAIN_BEGIN
RUN(everything);
RUN(the_rom);
RUN(what_it_refuses);
TEST_MAIN_END
