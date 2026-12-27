// Every instruction of the SH-2, translated and interpreted: single_run.hpp says how.
#include "single_run.hpp"

extern const nue::legacy::sh::CodeModule cases_module, jumps_module;          // made by nue_sh_recomp (guests.cmake)

using namespace nue::legacy::sh;
using namespace nue::legacy::sh::test;

namespace {

constexpr Profile kProfile = Profile::sh2;
constexpr uint32_t kRam = ram_of(kProfile), kProgram = program_of(kProfile);
using Test = SingleTest<PipelineMemory<kProfile>, kProfile>;

Test instructions() { return Test(NUE_GUEST_DIR_cases_sh2 "/cases_sh2.nshp", cases_module, kRamBytes, kRam + kData); }
Test jumps() { return Test(NUE_GUEST_DIR_interp_jumps_sh2 "/interp_jumps_sh2.nshp", jumps_module, kRamBytes, kRam + kData); }

}  // namespace

TEST_CASE(integer_memory_system) { CHECK_EQ(instructions().instructions(all_cases(kProfile, kProgram)), 0u); }
TEST_CASE(jumps_and_slots) { CHECK_EQ(jumps().jumps(all_jumps(kProfile, kProgram)), 0u); }
TEST_CASE(no_row_is_left_out) { check_rows(kProfile); }
TEST_CASE(mistakes_are_noticed) {
    Test one = instructions(), two = jumps();
    for (const MistakeCase& m : mistakes<PipelineMemory<kProfile>, kProfile>(one.machine().interpreter))
        check_noticed(m, one.instructions(all_cases(kProfile, kProgram), &m) + two.jumps(all_jumps(kProfile, kProgram), &m));
}

TEST_MAIN_BEGIN
RUN(integer_memory_system);
RUN(jumps_and_slots);
RUN(no_row_is_left_out);
RUN(mistakes_are_noticed);
TEST_MAIN_END
