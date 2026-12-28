// Every instruction of the Emotion Engine that the recompiler translates, with registers and numbers at random (make_every.hpp), interpreted and translated (differential.hpp).
#include "differential.hpp"
#include "mips/ee_float_memory.h"

using namespace nue::legacy::mips;
using namespace nue::legacy::mips::test;

extern const CodeModule<R5900Context> allee_module;

namespace {
struct Env { using Context = R5900Context; using Memory = UnitMemory; };
}  // namespace

TEST_CASE(every_instruction) {
    Guest<Env> guest{"every_r5900", NUE_GUEST_DIR_every_r5900 "/every_r5900.nmp", allee_module, true};
    guest.unfinished = guest.module.sections[0].entry_count / 25;
    compare_both_ways<Env>(guest);
}

TEST_MAIN_BEGIN
RUN(every_instruction);
TEST_MAIN_END
