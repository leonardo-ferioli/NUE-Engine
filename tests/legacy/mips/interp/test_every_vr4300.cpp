// Every instruction of the VR4300 that the recompiler translates, with registers and numbers at random (make_every.hpp), interpreted and translated (differential.hpp).
#include "differential.hpp"

using namespace nue::legacy::mips;
using namespace nue::legacy::mips::test;

extern const CodeModule<Vr4300Context> all64_module;

namespace {
struct Env { using Context = Vr4300Context; using Memory = FlatBigEndianMemory; };
}  // namespace

TEST_CASE(every_instruction) {
    Guest<Env> guest{"every_vr4300", NUE_GUEST_DIR_every_vr4300 "/every_vr4300.nmp", all64_module, false};
    guest.unfinished = guest.module.sections[0].entry_count / 25;
    compare_both_ways<Env>(guest);
}

TEST_MAIN_BEGIN
RUN(every_instruction);
TEST_MAIN_END
