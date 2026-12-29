// nue_dreamcast_program on a disc that the test writes: what it prints is not compared, its files are; and what it does with mistakes in a project.
#include "loader_files.hpp"
#include "loader_images.hpp"

#include "nue_legacy/sh/program.hpp"

#include <cstdlib>

using namespace loader_test;
namespace sh = nue::legacy::sh;

static bool runs(const std::vector<std::string>& arguments) {
    std::string command = "\"" NUE_DREAMCAST_PROGRAM "\"";
    for (const std::string& a : arguments) command += " \"" + a + "\"";
#ifdef _WIN32
    command = "\"" + command + "\"";                               // cmd takes one pair away
#endif
    std::fflush(stdout);
    return std::system(command.c_str()) == 0;
}

TEST_CASE(the_program_of_a_disc) {
    const Folder folder("tool");
    DiscWriter w;
    const Bytes boot = noise(50001, 51), stage = noise(9000, 52);
    w.add("1ST_READ.BIN", boot);
    w.add("DATA/STAGE.BIN", stage);
    const std::string disc = write_gdi(folder, w.gd_rom(), 2352), out = folder.name("game.nshp");
    CHECK(runs({disc}));
    CHECK(runs({disc, out}));
    sh::Program p;
    std::string error;
    CHECK(sh::Program::load_file(out, &p, &error));
    CHECK(p.entry == 0x8C010000 && p.sections.size() == 1 && p.sections[0].bytes == boot && p.sections[0].resident && p.name == "A DISC OF THE TESTS");

    const std::string project = folder.write("project.toml", std::string("name = \"game\"\n[[file]]\nname = \"DATA/STAGE.BIN\"\naddress = 0x8C400000\noffset = 0x100\nsize = 0x1000\nsection = \"stage\"\n"
                                                                         "[[file]]\nname = \"DATA/STAGE.BIN\"\naddress = 0x8C500000\ncode = false\nresident = true\n"));
    CHECK(runs({disc, out, project}));
    p = {};
    CHECK(sh::Program::load_file(out, &p, &error));
    CHECK(p.name == "game" && p.sections.size() == 3);
    if (p.sections.size() != 3) return;
    CHECK(p.sections[1].name == "stage" && p.sections[1].address == 0x8C400000 && p.sections[1].code && !p.sections[1].resident && p.sections[1].bytes == Bytes(stage.begin() + 0x100, stage.begin() + 0x1100));
    CHECK(p.sections[2].name == "STAGE.BIN" && p.sections[2].address == 0x8C500000 && !p.sections[2].code && p.sections[2].resident && p.sections[2].bytes == stage);
}

TEST_CASE(mistakes) {
    const Folder folder("tool_mistakes");
    DiscWriter w;
    w.add("1ST_READ.BIN", noise(5000, 53));
    const std::string disc = write_gdi(folder, w.gd_rom(), 2048), out = folder.name("game.nshp");
    CHECK(!runs({}));
    CHECK(!runs({folder.name("none.gdi"), out}));
    for (const char* text : {"name = ", "nam = \"game\"\n", "boot = \"other\"\n", "file = 3\n", "[[file]]\nname = \"1ST_READ.BIN\"\n", "[[file]]\naddress = 0x8C400000\n", "[[file]]\nname = \"1ST_READ.BIN\"\naddress = -1\n",
                             "[[file]]\nname = \"1ST_READ.BIN\"\naddress = 0x8C400000\nadress = 1\nsection = \"s\"\n", "[[file]]\nname = \"NONE.BIN\"\naddress = 0x8C400000\n"}) {
        CHECK(!runs({disc, out, folder.write("project.toml", std::string(text))}));
        CHECK(!std::filesystem::exists(out));
    }
    CHECK(!runs({disc, out, folder.name("none.toml")}));
}

TEST_MAIN_BEGIN
    RUN(the_program_of_a_disc);
    RUN(mistakes);
TEST_MAIN_END
