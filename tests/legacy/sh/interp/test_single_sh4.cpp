// Every instruction of the SH-4, translated and interpreted: single_run.hpp says how. Floating point has a guest with another memory (fpu_memory.hpp).
#include "single_run.hpp"

extern const nue::legacy::sh::CodeModule cases_module, rows_module, jumps_module;          // made by nue_sh_recomp (guests.cmake)

using namespace nue::legacy::sh;
using namespace nue::legacy::sh::test;

namespace {

constexpr Profile kProfile = Profile::sh4;
constexpr uint32_t kRam = ram_of(kProfile), kProgram = program_of(kProfile);
using Test = SingleTest<PipelineMemory<kProfile>, kProfile>;
using FpuTest = SingleTest<FpuMemory, kProfile>;

Test instructions() { return Test(NUE_GUEST_DIR_cases_sh4 "/cases_sh4.nshp", cases_module, kRamBytes, kRam + kData); }
Test jumps() { return Test(NUE_GUEST_DIR_interp_jumps_sh4 "/interp_jumps_sh4.nshp", jumps_module, kRamBytes, kRam + kData); }
FpuTest floating() { return FpuTest(NUE_GUEST_DIR_interp_fpu "/interp_fpu.nshp", rows_module, kFpuRamBytes, kFpuRam + 0x30000); }

}  // namespace

TEST_CASE(integer_memory_system) { CHECK_EQ(instructions().instructions(all_cases(kProfile, kProgram)), 0u); }
TEST_CASE(floating_point) { CHECK_EQ(floating().instructions(all_fpu_cases(kFpuProgram)), 0u); }
TEST_CASE(jumps_and_slots) { CHECK_EQ(jumps().jumps(all_jumps(kProfile, kProgram)), 0u); }
TEST_CASE(no_row_is_left_out) { check_rows(kProfile); }
TEST_CASE(mistakes_are_noticed) {
    Test one = instructions(), two = jumps();
    FpuTest three = floating();
    for (const MistakeCase& m : mistakes<PipelineMemory<kProfile>, kProfile>(one.machine().interpreter)) {
        if (isa::row(m.op).flags & isa::kFpu) continue;
        check_noticed(m, one.instructions(all_cases(kProfile, kProgram), &m) + two.jumps(all_jumps(kProfile, kProgram), &m));
    }
    for (const MistakeCase& m : mistakes<FpuMemory, kProfile>(three.machine().interpreter))
        if (isa::row(m.op).flags & isa::kFpu) check_noticed(m, three.instructions(all_fpu_cases(kFpuProgram), &m));
}

TEST_MAIN_BEGIN
RUN(integer_memory_system);
RUN(floating_point);
RUN(jumps_and_slots);
RUN(no_row_is_left_out);
RUN(mistakes_are_noticed);
TEST_MAIN_END
