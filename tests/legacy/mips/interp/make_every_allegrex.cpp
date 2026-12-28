// The guest of test_every_allegrex: every instruction of the PSP's processor that the recompiler translates, jumps and branches aside (make_every.hpp).
#include "make_every.hpp"

int main(int argc, char** argv) {
    if (argc != 2) return 2;
    using namespace nue::legacy::mips;
    return test::make_every(argv[1], "every_allegrex", Profile::allegrex, "prefix = \"allpsp_\"\ncheckpoints = true\nfiles = 4");
}
