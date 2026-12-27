// The guests of the pipeline tests, interpreted as the SH-2: sums, calls, a jump table, slots, returns that go elsewhere, tasks (pipeline_first.hpp, the results of cpu_sh.md 9.3), then time and interrupts (interp_scenarios.hpp).
#define SH_PROFILE ::nue::legacy::sh::Profile::sh2
#include "pipeline_memory.hpp"

#define INTERPRETED_BEGIN ::nue::legacy::sh::test::program_of(SH_PROFILE)
#define INTERPRETED_END (::nue::legacy::sh::test::ram_of(SH_PROFILE) + ::nue::legacy::sh::test::kRamBytes)
#include "interp_program.hpp"

static bool everything_is_interpreted() { return true; }

#define PIPELINE_FILE NUE_GUEST_DIR_pipeline_sh2 "/pipeline_sh2.nshp"
#define PIPELINE_MODULE kInterpretedModule
#define PIPELINE_RAM ram_of(SH_PROFILE)
#include "interp_scenarios.hpp"

TEST_MAIN_BEGIN
RUN_FIRST_TESTS
RUN_SCENARIOS
TEST_MAIN_END
