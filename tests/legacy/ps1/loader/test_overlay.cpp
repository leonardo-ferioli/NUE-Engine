// What a project writes about an overlay, and the program that comes of it.
#include "nue_legacy/ps1/loader/overlay.hpp"

#include "loader_support.hpp"
#include "nue_test.h"

using namespace nue::legacy;
using namespace nue::legacy::ps1;

TEST_CASE(descriptions) {
    Overlay o;
    std::string error;
    CHECK(parse_overlay("battle=DATA/A,B.BIN,0x800,4096,0x80100000,18446744073709551615", &o, &error));
    CHECK_STR(o.name.c_str(), "battle");
    CHECK_STR(o.file.c_str(), "DATA/A,B.BIN");
    CHECK(o.offset == 0x800 && o.size == 4096 && o.address == 0x80100000 && o.key == UINT64_MAX);
    CHECK(parse_overlay("a==,0,0,0,0XfF", &o, &error));                      // everything behind the first `=`
    CHECK_STR(o.file.c_str(), "=");
    CHECK_EQ(o.key, uint64_t(255));
    for (const char* bad : {"", "x", "=f,0,0,0,0", "a=0,0,0,0", "a=,0,0,0,0", "a=f,0,0,0,", "a=f,0,0,0,0x", "a=f,0,0,zero,1", "a=f,-1,0,0,1", "a=f,0,0x100000000,0,1", "a=f,1F,0,0,1", "a=f,0,0,0,18446744073709551616", "a/b=f,0,0,0,1"}) {
        error.clear();
        const bool taken = parse_overlay(bad, &o, &error);
        if (taken) std::printf("  \"%s\" was taken\n", bad);
        CHECK(!taken && !error.empty());
    }
}

TEST_CASE(programs) {
    std::vector<uint8_t> file(0x1000);
    for (size_t n = 0; n < file.size(); ++n) file[n] = uint8_t(n / 16);
    Overlay o{"field", "A.BIN", 0x100, 0x200, 0x80100000, 7};
    mips::Program p;
    std::string error;
    CHECK(program_from_overlay(o, file, &p, &error));
    CHECK(p.profile == mips::Profile::r3000a && !p.entry && !p.gp && p.sections.size() == 1);
    CHECK_STR(p.name.c_str(), "field");
    const mips::ProgramSection& s = p.sections[0];
    CHECK_STR(s.name.c_str(), "field");
    CHECK(s.code && s.key == 7 && s.address == 0x80100000 && s.size == 0x200 && s.bytes.size() == 0x200);
    CHECK(!std::memcmp(s.bytes.data(), file.data() + 0x100, 0x200));
    o.size = 0;                                                              // to the end of the file
    CHECK(program_from_overlay(o, file, &p, &error) && p.sections[0].size == 0xF00);
    o.address = 0x001FF100;
    CHECK(program_from_overlay(o, file, &p, &error));                        // its last byte is the console's last one
    for (const Overlay& bad : {Overlay{"a", "f", 0x1000, 0, 0x80100000, 1}, Overlay{"a", "f", 0xFF0, 0x11, 0x80100000, 1}, Overlay{"a", "f", 0, 0, 0x80100002, 1}, Overlay{"a", "f", 0, 0, 0x801FF004, 1}, Overlay{"a", "f", 0, 0, 0xFFFFF000, 1}}) {
        error.clear();
        CHECK(!program_from_overlay(bad, file, &p, &error) && !error.empty());
    }
}

TEST_MAIN_BEGIN
RUN(descriptions);
RUN(programs);
TEST_MAIN_END
