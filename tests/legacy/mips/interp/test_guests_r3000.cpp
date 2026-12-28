// The guests of the R3000A and of the PlayStation 2's I/O processor, every function of them interpreted and translated (differential.hpp).
#include "differential.hpp"
#include "mips/pipeline_mirrored.h"

using namespace nue::legacy::mips;
using namespace nue::legacy::mips::test;

extern const CodeModule<R3000Context> r3k_module, module;

namespace {
struct MirroredEnv { using Context = R3000Context; using Memory = MirroredMemory; };
struct FlatEnv { using Context = R3000Context; using Memory = FlatMemory; };
}  // namespace

TEST_CASE(playstation) {
    // `idle` waits for ever. The translation of `hooked` has a line of C++ in it that its configuration asked for, so it must come out different, and nobody else may call it
    compare_both_ways<MirroredEnv>({.name = "pipeline_r3000", .file = NUE_GUEST_DIR_pipeline_r3000 "/pipeline_r3000.nmp", .module = r3k_module, .counts = true, .left_out = {"idle"}, .different = {"hooked"}, .not_called = {"hooked"}});
}
TEST_CASE(io_processor) {
    compare_both_ways<FlatEnv>({.name = "pipeline_iop", .file = NUE_GUEST_DIR_pipeline_iop "/pipeline_iop.nmp", .module = ::module, .counts = false, .profile = Profile::iop});
}

TEST_MAIN_BEGIN
RUN(playstation);
RUN(io_processor);
TEST_MAIN_END
