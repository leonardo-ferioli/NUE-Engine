// nue_ps1_program from the outside: a disc image written here goes in, the program descriptions come out and are loaded again.
#include "nue_legacy/disc/iso9660.hpp"
#include "nue_legacy/mips/program.hpp"

#include "loader_support.hpp"
#include "nue_test.h"

#include <cstdio>
#include <cstdlib>

using namespace nue::legacy;

// In the folder that the test runs in, with names that no other test has.
static const char* const kDisc = "ps1_loader_tool.iso";
static const char* const kExe = "ps1_loader_tool.exe_file";
static const char* const kLoose = "ps1_loader_tool_unpacked.bin";
static const char* const kOut = "ps1_loader_tool_main.nmp";
static const char* const kFirst = "ps1_loader_tool_first.nmp";
static const char* const kSecond = "ps1_loader_tool_second.nmp";

static int run(const std::string& arguments) {
    std::string line = std::string("\"") + NUE_PS1_PROGRAM + "\" " + arguments;
#ifdef _WIN32
    line = "\"" + line + "\"";                                               // cmd takes the outer pair away
#endif
    std::printf("  %s\n", line.c_str());
    return std::system(line.c_str());
}
static void write(const char* path, const std::vector<uint8_t>& bytes) {
    std::FILE* f = std::fopen(path, "wb");
    CHECK(f != nullptr);
    if (!f) return;
    CHECK_EQ(std::fwrite(bytes.data(), 1, bytes.size(), f), bytes.size());
    std::fclose(f);
}

static std::vector<uint8_t> overlay_file() {
    std::vector<uint8_t> v(0x1800);
    for (size_t n = 0; n < v.size(); ++n) v[n] = uint8_t(n / 0x800 * 0x40 + n % 61);
    return v;
}

TEST_CASE(a_disc_with_overlays) {
    ExeFields f;
    f.size = 0x1000;
    const std::vector<uint8_t> exe = make_exe(f), data = overlay_file();
    disc::ImageBuilder b;
    b.add("SYSTEM.CNF", bytes_of("BOOT = cdrom:\\SLUS_123.45;1\r\nTCB = 4\r\nEVENT = 10\r\nSTACK = 801FFFF0\r\n"));
    b.add("SLUS_123.45", exe);
    b.add("DATA/OVL.BIN", data);
    write(kDisc, b.build("TEST"));
    write(kLoose, data);
    for (const char* path : {kOut, kFirst, kSecond}) std::remove(path);
    CHECK_EQ(run(std::string("--overlay ps1_loader_tool_first=DATA/OVL.BIN,0x800,0x800,0x80100000,1 ") + kDisc + " --overlay ps1_loader_tool_second=" + kLoose + ",0x1000,0,0x80100000,2 " + kOut), 0);

    mips::Program p;
    std::string error;
    CHECK(mips::Program::load_file(kOut, &p, &error));
    CHECK_STR(p.name.c_str(), "SLUS_123.45");
    CHECK(p.entry == f.pc && p.gp == f.gp && p.sections.size() == 1);
    if (p.sections.size() == 1) CHECK(p.sections[0].address == 0x80010000 && p.sections[0].code && !p.sections[0].key && p.sections[0].bytes == std::vector<uint8_t>(exe.begin() + 0x800, exe.end()));
    CHECK(mips::Program::load_file(kFirst, &p, &error));
    if (p.sections.size() == 1) CHECK(p.sections[0].address == 0x80100000 && p.sections[0].key == 1 && p.sections[0].bytes == std::vector<uint8_t>(data.begin() + 0x800, data.begin() + 0x1000));
    CHECK(mips::Program::load_file(kSecond, &p, &error));                    // a file of this machine, to its end
    if (p.sections.size() == 1) CHECK(p.sections[0].address == 0x80100000 && p.sections[0].key == 2 && p.sections[0].bytes == std::vector<uint8_t>(data.begin() + 0x1000, data.end()));
}

TEST_CASE(an_executable) {
    write(kExe, make_exe({}));
    std::remove(kOut);
    CHECK_EQ(run(std::string(kExe) + " " + kOut), 0);
    mips::Program p;
    std::string error;
    CHECK(mips::Program::load_file(kOut, &p, &error));
    CHECK_STR(p.name.c_str(), kExe);
}

TEST_CASE(refusals) {
    std::vector<uint8_t> damaged = make_exe({});
    damaged.pop_back();
    write(kExe, damaged);
    CHECK(run(std::string(kExe) + " " + kOut) != 0);
    CHECK(run(std::string("ps1_loader_tool_there_is_none.iso ") + kOut) != 0);
    CHECK(run(kDisc) != 0);                                                  // no place to write to
    CHECK(run(std::string("--overlay a=DATA/GONE.BIN,0,0,0x80100000,1 ") + kDisc + " " + kOut) != 0);
    CHECK(run(std::string("--overlay a=DATA/OVL.BIN,0,0,0x80200000,1 ") + kDisc + " " + kOut) != 0);
    CHECK(run(std::string("--overlay a=DATA/OVL.BIN,0,0,0x80100000,1 --overlay a=DATA/OVL.BIN,0,0,0x80100000,2 ") + kDisc + " " + kOut) != 0);
    for (const char* path : {kDisc, kExe, kLoose, kOut, kFirst, kSecond}) std::remove(path);
}

TEST_MAIN_BEGIN
RUN(a_disc_with_overlays);
RUN(an_executable);
RUN(refusals);
TEST_MAIN_END
