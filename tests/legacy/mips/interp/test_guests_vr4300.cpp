// The guests of the Nintendo 64's processor, every function of them interpreted and translated (differential.hpp).
#include "differential.hpp"

using namespace nue::legacy::mips;
using namespace nue::legacy::mips::test;

extern const CodeModule<Vr4300Context> n64_module, fpu64_module;

namespace {
struct N64Env { using Context = Vr4300Context; using Memory = FlatBigEndianMemory; };
}  // namespace

// `coprocessor` ends with an eret: it goes on wherever the host says, and who called it through a pointer does not look
TEST_CASE(whole_numbers) { compare_both_ways<N64Env>({.name = "pipeline_vr4300", .file = NUE_GUEST_DIR_pipeline_vr4300 "/pipeline_vr4300.nmp", .module = n64_module, .counts = false, .not_called = {"coprocessor"}}); }
TEST_CASE(floating_point) { compare_both_ways<N64Env>({"fpu_vr4300", NUE_GUEST_DIR_fpu_vr4300 "/fpu_vr4300.nmp", fpu64_module, false}); }

TEST_MAIN_BEGIN
RUN(whole_numbers);
RUN(floating_point);
TEST_MAIN_END
