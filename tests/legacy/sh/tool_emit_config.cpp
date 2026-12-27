// The configuration file and the program that it means: sections from files of their own, what it says about sections that a program has, copies, seeds, and every way in which it can be wrong.
#include "asm/assembler.hpp"
#include "config/config.hpp"
#include "nue_legacy/sh/module.hpp"
#include "nue_test.h"

#include <chrono>
#include <filesystem>
#include <fstream>

using namespace nue::legacy::sh;
using namespace nue::legacy::sh::recomp;

namespace fs = std::filesystem;

// A folder that goes away with the test.
struct Folder {
    fs::path path = fs::temp_directory_path() / ("nue_sh_config_" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    Folder() { fs::create_directories(path); }
    ~Folder() { std::error_code ignored; fs::remove_all(path, ignored); }
    void write(const std::string& name, const std::string& content) const { std::ofstream(path / name, std::ios::binary) << content; }
    std::string at(const std::string& name) const { return (path / name).generic_string(); }
};

struct Read {
    Config config;
    Program program;
    std::string error;                                             // empty: both could be read
};
static Read load(const Folder& f, const std::string& toml) {
    f.write("test.toml", toml);
    Read r;
    if (read_config(f.at("test.toml"), &r.config, &r.error)) read_program(r.config, &r.program, &r.error);
    return r;
}
static bool refuses(const Folder& f, const std::string& toml, const std::string& message) {
    const Read r = load(f, toml);
    if (r.error.find(message) != std::string::npos) return true;
    std::printf("  \"%s\" does not say \"%s\"\n", r.error.c_str(), message.c_str());
    return false;
}
static bool names(const Program& p, uint32_t section, uint32_t address, const std::string& name = "") {
    for (const ProgramFunction& f : p.functions) if (f.section == section && f.address == address && f.name == name) return true;
    return false;
}

TEST_CASE(sections_from_files) {
    const Folder f;
    const std::string bytes("\x0B\x00\x09\x00\x01\x02\x03\x04", 8);
    f.write("one.bin", bytes);
    f.write("seeds.txt", "; a comment\n8C010004\nmain 8C010002 ; another\n\nother 8C010006\n8D000000\n");
    char hash[24];
    std::snprintf(hash, sizeof hash, "%016llx", static_cast<unsigned long long>(code_hash(reinterpret_cast<const uint8_t*>(bytes.data()), 8)));
    const std::string head = "[main]\nprofile = \"sh4\"\nentry = 0x8C010000\nname = \"game\"\nfiles = 3\nseeds = \"seeds.txt\"\n";
    const Read r = load(f, head + "[[section]]\nname = \"main\"\nfile = \"one.bin\"\naddress = 0x8C010000\nresident = true\nhash = \"" + hash +
                               "\"\nfunctions = [ { address = 0x8C010000, size = 4, name = \"start\" } ]\nignored = [ { address = 0x8C010004, size = 2 } ]\n");
    CHECK_STR(r.error.c_str(), "");
    CHECK(r.config.files == 3 && r.config.output == f.at("generated") && !r.config.checkpoints);
    CHECK(r.program.profile == Profile::sh4 && r.program.entry == 0x8C010000 && r.program.name == "game" && r.program.sections.size() == 1);
    if (r.program.sections.size() == 1) {
        const ProgramSection& s = r.program.sections[0];
        CHECK(s.resident && s.code && s.address == 0x8C010000 && s.bytes.size() == 8 && s.bytes[7] == 4 && s.ignored.size() == 1);
    }
    CHECK_EQ(r.program.functions.size(), size_t(3));               // the seeds of another section, and of no section, are not among them
    CHECK(names(r.program, 0, 0x8C010000, "start") && names(r.program, 0, 0x8C010004) && names(r.program, 0, 0x8C010002));

    const std::string section = "[[section]]\nname = \"main\"\naddress = 0x8C010000\n";
    CHECK(refuses(f, head + section + "file = \"one.bin\"\nhash = \"0123456789abcdef\"\n", "is not the one that the configuration is for (" + std::string(hash) + ")"));
    CHECK(refuses(f, head + section + "file = \"two.bin\"\n", "cannot open"));
    CHECK(refuses(f, head + section, "the program has no section main"));
    CHECK(refuses(f, head + "[[section]]\nfile = \"one.bin\"\n", "without a name"));
    CHECK(refuses(f, head + "[[section]]\nname = \"main\"\naddress = 0x8C010001\nfile = \"one.bin\"\n", "odd address"));
    CHECK(refuses(f, "[main]\nname = \"game\"\n", "neither a `program` nor a [[section]]"));
    CHECK(refuses(f, "[main]\n" + section + "file = \"one.bin\"\n", "needs a `profile`"));
    CHECK(refuses(f, "[main\n", "cannot read the configuration"));
    CHECK(refuses(f, "[main]\nprogram = \"nothing.nshp\"\n", "cannot open"));
    f.write("seeds.txt", "8C01000Z\n");
    CHECK(refuses(f, head + section + "file = \"one.bin\"\n", "not an address: 8C01000Z"));
}

TEST_CASE(a_program_and_its_copies) {
    const Folder f;
    test::Assembler a(0x06004000, Profile::sh2);
    a.function("start");
    for (int i = 0; i < 4; ++i) { a.rts(); a.nop(); }
    Program p = a.program("main");
    p.sections[0].ignored = {{0x06004006, 2}};
    CHECK(p.save_file(f.at("game.nshp")));
    const std::string head = "[main]\nprogram = \"game.nshp\"\n", copy = "[[copy]]\nfrom = 0x06004004\nto = 0x06001000\nsize = 8\n";
    const Read r = load(f, head + copy + "[[section]]\nname = \"main\"\nresident = false\nchanging_literals = [ 0x06004008 ]\n[[section]]\nname = \"copy_06001000\"\nfunctions = [ { address = 0x06001004, name = \"second\" } ]\n");
    CHECK_STR(r.error.c_str(), "");
    CHECK(r.program.profile == Profile::sh2 && r.program.sections.size() == 2);
    if (r.program.sections.size() == 2) {
        const ProgramSection &main = r.program.sections[0], &copied = r.program.sections[1];
        CHECK(!main.resident && main.code);                        // what the file says wins over the program
        CHECK(copied.name == "copy_06001000" && copied.address == 0x06001000 && !copied.resident && copied.code);
        CHECK(copied.bytes == std::vector<uint8_t>(main.bytes.begin() + 4, main.bytes.begin() + 12));
        CHECK(copied.ignored.size() == 1 && copied.ignored[0].address == 0x06001002);
        CHECK(names(r.program, 1, 0x06001000) && names(r.program, 1, 0x06001004, "second") && names(r.program, 0, 0x06004000, "start"));
        const SectionConfig* c = r.config.section("copy_06001000");
        CHECK(c && c->changing_literals.count(0x06001004) == 1);
    }
    CHECK(refuses(f, head + "[[copy]]\nfrom = 0x06004004\nto = 0x06001000\nsize = 16\n", "is not in the program"));
    CHECK(refuses(f, head + "[[copy]]\nfrom = 0x06004004\nto = 0x06001001\nsize = 4\n", "even addresses"));
    CHECK(refuses(f, head + "[[copy]]\nfrom = 0x06004004\nto = 0x06001000\n", "`size`"));
}

TEST_MAIN_BEGIN
RUN(sections_from_files);
RUN(a_program_and_its_copies);
TEST_MAIN_END
