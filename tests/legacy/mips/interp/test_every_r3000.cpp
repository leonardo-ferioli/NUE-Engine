// Every instruction of the R3000A that the recompiler translates, with registers and numbers at random (make_every.hpp), interpreted and translated (differential.hpp).
#include "differential.hpp"

using namespace nue::legacy::mips;
using namespace nue::legacy::mips::test;

extern const CodeModule<R3000Context> all3_module;

namespace {
struct Env { using Context = R3000Context; using Memory = FlatMemory; };
}  // namespace

TEST_CASE(every_instruction) {
    Guest<Env> guest{"every_r3000", NUE_GUEST_DIR_every_r3000 "/every_r3000.nmp", all3_module, true};
    guest.unfinished = guest.module.sections[0].entry_count / 25;
    compare_both_ways<Env>(guest);
}

TEST_MAIN_BEGIN
RUN(every_instruction);
TEST_MAIN_END
