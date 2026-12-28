// Every instruction of the PSP's processor that the recompiler translates, with registers and numbers at random (make_every.hpp), interpreted and translated (differential.hpp).
#include "differential.hpp"

using namespace nue::legacy::mips;
using namespace nue::legacy::mips::test;

extern const CodeModule<AllegrexContext> allpsp_module;

namespace {
struct Env { using Context = AllegrexContext; using Memory = FlatMemory; };
}  // namespace

TEST_CASE(every_instruction) {
    Guest<Env> guest{"every_allegrex", NUE_GUEST_DIR_every_allegrex "/every_allegrex.nmp", allpsp_module, true};
    guest.nearest = true;                                                // in another mode the vector unit's translation differs where a function does not set it (src/legacy/mips/ops_vfpu.md)
    guest.unfinished = guest.module.sections[0].entry_count / 25;
    compare_both_ways<Env>(guest);
}

TEST_MAIN_BEGIN
RUN(every_instruction);
TEST_MAIN_END
