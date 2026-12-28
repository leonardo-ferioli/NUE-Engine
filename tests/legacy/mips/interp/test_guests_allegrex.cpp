// The guests of the PSP's processor without its vector unit, every function of them interpreted and translated (differential.hpp).
#include "differential.hpp"

using namespace nue::legacy::mips;
using namespace nue::legacy::mips::test;

extern const CodeModule<AllegrexContext> psp_module, fpu32_module, psp32_module;

namespace {
struct PspEnv { using Context = AllegrexContext; using Memory = FlatMemory; };
}  // namespace

TEST_CASE(shared_functions) { compare_both_ways<PspEnv>({"pipeline_allegrex", NUE_GUEST_DIR_pipeline_allegrex "/pipeline_allegrex.nmp", psp_module, true}); }
TEST_CASE(floating_point) { compare_both_ways<PspEnv>({"fpu_allegrex", NUE_GUEST_DIR_fpu_allegrex "/fpu_allegrex.nmp", fpu32_module, false}); }
TEST_CASE(additions) { compare_both_ways<PspEnv>({"allegrex", NUE_GUEST_DIR_allegrex "/allegrex.nmp", psp32_module, false}); }

TEST_MAIN_BEGIN
RUN(shared_functions);
RUN(floating_point);
RUN(additions);
TEST_MAIN_END
