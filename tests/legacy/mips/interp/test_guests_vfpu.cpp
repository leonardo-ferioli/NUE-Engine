// The guests of the PSP's vector unit, every function of them interpreted and translated (differential.hpp). In the usual rounding mode: in another one the translation differs where a function does not set it
// (src/legacy/mips/ops_vfpu.md).
#include "differential.hpp"

using namespace nue::legacy::mips;
using namespace nue::legacy::mips::test;

extern const CodeModule<AllegrexContext> vfpu_module, vflow_module;

namespace {
struct PspEnv { using Context = AllegrexContext; using Memory = FlatMemory; };
}  // namespace

TEST_CASE(operations) { compare_both_ways<PspEnv>({.name = "vfpu", .file = NUE_GUEST_DIR_vfpu "/vfpu.nmp", .module = vfpu_module, .counts = false, .nearest = true}); }
TEST_CASE(prefixes_and_branches) { compare_both_ways<PspEnv>({.name = "vfpu_flow", .file = NUE_GUEST_DIR_vfpu_flow "/vfpu_flow.nmp", .module = vflow_module, .counts = true, .nearest = true}); }

TEST_MAIN_BEGIN
RUN(operations);
RUN(prefixes_and_branches);
TEST_MAIN_END
