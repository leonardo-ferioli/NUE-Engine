// Every integer, memory and system instruction of the SH-2, interpreted, against the second model of them that the recompiler's test has (pipeline_run_cases.hpp, pipeline_model.hpp): it shares nothing with ops/.
#define SH_PROFILE ::nue::legacy::sh::Profile::sh2
#include "pipeline_memory.hpp"

#define INTERPRETED_BEGIN ::nue::legacy::sh::test::program_of(SH_PROFILE)
#define INTERPRETED_END (::nue::legacy::sh::test::ram_of(SH_PROFILE) + ::nue::legacy::sh::test::kRamBytes)
#include "interp_program.hpp"

#define cases_module kInterpretedModule
#define CASES_FILE NUE_GUEST_DIR_cases_sh2 "/cases_sh2.nshp"
#include "pipeline_run_cases.hpp"
