// What the tool cannot translate, let through with `allow_unresolved`: the program is built, and says at run time where it got to. The guest is the second one of make_pipeline_r5900.cpp.
#include "pipeline_unresolved.h"

#include "mips/pipeline_checks.hpp"

using namespace nue::legacy::mips::test;

struct EeEnv { using Context = R5900Context; using Memory = FlatMemory; static constexpr Abi abi = Abi::eabi64; };
using Machine = PipelineMachine<EeEnv>;
static constexpr const char* kGuest = NUE_GUEST_DIR_pipeline_unresolved "/pipeline_unresolved.nmp";

// ps2autotests, tests/cpu/ee/branchdelay.expected (ISC, copyright (c) 2014 ps2autotests project contributors): "beq: delay branch: 00000002". Of four branches in each other's slots the second one's target is reached,
// after one instruction at the first one's.
TEST_CASE(branch_in_a_slot) {
    Machine m(kGuest, bad_module);
    CHECK_EQ(m.call("stacked_branches"), 2u);
}

TEST_CASE(a_word_that_is_no_instruction) {
    Machine m(kGuest, bad_module);
    CHECK_EQ(m.call("reaches_nonsense"), 4u);                            // the host of the test goes on, and the function returns; a console's stops here
    CHECK_EQ(m.untranslated.size(), size_t(1));
    CHECK_STR(m.untranslated[0].c_str(), "a word that is no instruction");
}

TEST_MAIN_BEGIN
RUN(branch_in_a_slot);
RUN(a_word_that_is_no_instruction);
TEST_MAIN_END
