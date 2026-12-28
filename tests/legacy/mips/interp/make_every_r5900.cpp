// The guest of test_every_r5900: every instruction of the Emotion Engine that the recompiler translates, jumps and branches aside (make_every.hpp).
#include "make_every.hpp"

int main(int argc, char** argv) {
    if (argc != 2) return 2;
    using namespace nue::legacy::mips;
    return test::make_every(argv[1], "every_r5900", Profile::r5900, "prefix = \"allee_\"\nruntime_header = \"mips/ee_float_memory.h\"\nchecked_returns = true\ncheckpoints = true\nfiles = 4");
}
