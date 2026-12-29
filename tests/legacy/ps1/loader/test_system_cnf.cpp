// SYSTEM.CNF in the forms that discs have. What each must give is the rule of the kernel (psx-spx "SYSTEM.CNF", OpenBIOS main.c), worked out by hand.
#include "nue_legacy/ps1/loader/boot.hpp"
#include "nue_legacy/ps1/loader/exe.hpp"

#include "nue_test.h"

#include <string>

using namespace nue::legacy::ps1;

static void is(const std::string& text, const char* boot, const char* argument, uint32_t threads, uint32_t events, uint32_t stack) {
    const SystemCnf c = parse_system_cnf(text);
    CHECK_STR(c.boot.c_str(), boot);
    CHECK_STR(c.argument.c_str(), argument);
    CHECK_EQ(c.threads, threads);
    CHECK_EQ(c.events, events);
    CHECK_EQ(c.stack, stack);
}

TEST_CASE(forms) {
    is("BOOT = cdrom:\\SLUS_123.45;1\r\nTCB = 5\r\nEVENT = 20\r\nSTACK = 801FFFF0\r\n", "cdrom:\\SLUS_123.45;1", "", 5, 0x20, 0x801FFFF0);
    is("BOOT=cdrom:SCES_000.01;1\nTCB=4\nEVENT=10\nSTACK=801fff00", "cdrom:SCES_000.01;1", "", 4, 16, 0x801FFF00);           // the last line has no end
    is("STACK\t=\t80100000\rEVENT  =1F\rBOOT =cdrom:\\EXE\\MAIN.EXE;1 one two\r", "cdrom:\\EXE\\MAIN.EXE;1", "one two", 4, 0x1F, 0x80100000);
    is("  BOOT = a\tb c\r\n", "a", "b c", 4, 16, 0x801FFF00);
    is("EVENT = 10H\r\nTCB = 3;\r\n", "cdrom:\\PSX.EXE;1", "", 3, 16, 0x801FFF00);                                             // a letter behind the number
}

TEST_CASE(what_is_missing_keeps_its_default) {
    is("", "cdrom:\\PSX.EXE;1", "", 4, 16, 0x801FFF00);
    is("BOOT\nTCB =\r\nEVENT = none\nSTACK 80100000\n", "cdrom:\\PSX.EXE;1", "", 4, 16, 0x801FFF00);                         // "none" begins with no digit
    is("BOOTS = x\nTCBS = 9\nVMODE = 9\n", "cdrom:\\PSX.EXE;1", "", 4, 16, 0x801FFF00);
    is(std::string("TCB = 6\0EVENT = 20", 18), "cdrom:\\PSX.EXE;1", "", 6, 16, 0x801FFF00);                                        // the text ends at a zero
    is("TCB = 6\nTCB = 7\n", "cdrom:\\PSX.EXE;1", "", 6, 16, 0x801FFF00);                                                      // the first one counts
}

TEST_CASE(lengths) {
    const std::string longest(127, 'x'), more(128, 'x');
    is("BOOT = " + longest + "\n", longest.c_str(), "", 4, 16, 0x801FFF00);
    is("BOOT = " + more + "\n", "cdrom:\\PSX.EXE;1", "", 4, 16, 0x801FFF00);                                                  // half a path would be another file's
    is("BOOT = a " + more + "\n", "a", longest.c_str(), 4, 16, 0x801FFF00);
}

TEST_CASE(paths) {
    const auto gives = [](const char* path, const char* wanted) { const std::string got = disc_path(path); CHECK_STR(got.c_str(), wanted); };
    gives("cdrom:\\SLUS_123.45;1", "SLUS_123.45;1");
    gives("cdrom:PSX.EXE;1", "PSX.EXE;1");
    gives("cdrom:\\\\EXE\\MAIN.EXE;1", "EXE/MAIN.EXE;1");
    gives("cdrom0:/A/B", "A/B");
    gives("DATA\\A.BIN", "DATA/A.BIN");
    gives("cdrom:", "");
}

TEST_MAIN_BEGIN
RUN(forms);
RUN(what_is_missing_keeps_its_default);
RUN(lengths);
RUN(paths);
TEST_MAIN_END
