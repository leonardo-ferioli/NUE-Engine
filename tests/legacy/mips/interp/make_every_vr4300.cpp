// The guest of test_every_vr4300: every instruction of the VR4300 that the recompiler translates, jumps and branches aside (make_every.hpp).
#include "make_every.hpp"

int main(int argc, char** argv) {
    if (argc != 2) return 2;
    using namespace nue::legacy::mips;
    return test::make_every(argv[1], "every_vr4300", Profile::vr4300, "prefix = \"all64_\"\nruntime_header = \"mips/pipeline_big_endian.h\"\nfiles = 2");
}
