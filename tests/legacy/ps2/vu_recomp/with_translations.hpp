// A test of programs is compiled twice here: once to collect its programs, and once to run it with their translations in place. The interpreter's own tests (tests/legacy/ps2/vu/test_*.cpp) are brought in unchanged; they
// ask for a `Unit`, and get this one.
//
//   make_x.cpp                                                   test_x.cpp
//     #define NUE_VU_COLLECT                                       #include "vu_x.h"
//     #include "with_translations.hpp"                             #define NUE_VU_PROGRAMS vu_x_programs
//     #define main run_tests                                       #include "with_translations.hpp"
//     #include "../vu/test_x.cpp"                                  #include "../vu/test_x.cpp"
//     #undef main
//     int main(int argc, char** argv) { return vu_test::collect(argc, argv, "vu_x", 1, "", run_tests); }
//
// The unit of the first one writes every program that it meets to a folder; that of the second one has the translations, and a program without one is a failure.
#pragma once

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <string>
#include <vector>

#define Unit PlainUnit
#include "../vu/unit_support.hpp"
#undef Unit

#include "nue_legacy/ps2/vu_recomp/programs.hpp"

namespace vu_test {

namespace vu_recomp = nue::legacy::ps2::vu_recomp;

#ifdef NUE_VU_COLLECT

inline std::string& program_folder() {
    static std::string folder;
    return folder;
}

struct Unit : PlainUnit {
    explicit Unit(unsigned number = 1) : PlainUnit(number) {
        vu.met = [number](uint32_t start, uint32_t begin, std::span<const uint8_t> code) {
            if (!vu_recomp::write_program(program_folder(), number, start, begin, code)) std::exit(1);
        };
    }
};

// The configuration first: a test may end the program by itself. What the test finds is not asked for here, it has a program of its own for that. `more` is added to [main].
inline int collect(int argc, char** argv, const char* name, unsigned files, const char* more, int (*tests)()) {
    if (argc != 2) return 2;
    const std::string folder = argv[1];
    program_folder() = folder + "/programs";
    std::FILE* const f = std::fopen((folder + "/" + name + ".toml").c_str(), "wb");
    if (!f) return 1;
    std::fprintf(f, "[main]\nname = \"%s\"\noutput = \"generated\"\nprograms = \"programs\"\nfiles = %u\n%s\n", name, files, more);
    std::fclose(f);
    tests();
    return 0;
}

#else

struct Unit : PlainUnit {
    explicit Unit(unsigned number = 1) : PlainUnit(number) {
        vu.add_natives(NUE_VU_PROGRAMS);
        vu.met = [](uint32_t start, uint32_t begin, std::span<const uint8_t> code) {
            ++nue_test::checks();
            ++nue_test::failures();
            std::printf("  FAIL: the program at %04X (%04X, %zu bytes) has no translation\n", start, begin, code.size());
        };
    }
};

#endif

}  // namespace vu_test
