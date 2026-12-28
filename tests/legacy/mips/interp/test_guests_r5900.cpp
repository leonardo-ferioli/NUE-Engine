// The guests of the Emotion Engine, every function of them interpreted and translated (differential.hpp).
#include "differential.hpp"
#include "mips/ee_float_memory.h"

using namespace nue::legacy::mips;
using namespace nue::legacy::mips::test;

extern const CodeModule<R5900Context> ee_module, eei_module, eef_module, eev_module;

namespace {
struct FlatEnv { using Context = R5900Context; using Memory = FlatMemory; };
struct UnitEnv { using Context = R5900Context; using Memory = UnitMemory; };
}  // namespace

TEST_CASE(shared_functions) { compare_both_ways<FlatEnv>({"pipeline_r5900", NUE_GUEST_DIR_pipeline_r5900 "/pipeline_r5900.nmp", ee_module, true}); }
TEST_CASE(whole_numbers) { compare_both_ways<FlatEnv>({"ee_int", NUE_GUEST_DIR_ee_int "/ee_int.nmp", eei_module, true}); }
TEST_CASE(floating_point) { compare_both_ways<FlatEnv>({"ee_float", NUE_GUEST_DIR_ee_float "/ee_float.nmp", eef_module, true}); }
TEST_CASE(vector_unit_0) { compare_both_ways<UnitEnv>({"ee_float_vu0", NUE_GUEST_DIR_ee_float_vu0 "/ee_float_vu0.nmp", eev_module, true}); }

TEST_MAIN_BEGIN
RUN(shared_functions);
RUN(whole_numbers);
RUN(floating_point);
RUN(vector_unit_0);
TEST_MAIN_END
