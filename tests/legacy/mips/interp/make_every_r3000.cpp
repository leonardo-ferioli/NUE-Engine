// The guest of test_every_r3000: every instruction of the R3000A that the recompiler translates, jumps and branches aside (make_every.hpp).
#include "make_every.hpp"

int main(int argc, char** argv) {
    if (argc != 2) return 2;
    using namespace nue::legacy::mips;
    return test::make_every(argv[1], "every_r3000", Profile::r3000a, "prefix = \"all3_\"\nchecked_returns = true\ncheckpoints = true");
}
