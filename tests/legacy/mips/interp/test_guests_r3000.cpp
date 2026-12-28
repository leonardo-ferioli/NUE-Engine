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
    // `idle` waits for ever, and the translation of `hooked` has a line of C++ in it that its configuration asked for
    compare_both_ways<MirroredEnv>({"pipeline_r3000", NUE_GUEST_DIR_pipeline_r3000 "/pipeline_r3000.nmp", r3k_module, true, {"idle", "hooked"}, {"hooked"}});
}
TEST_CASE(io_processor) {
    compare_both_ways<FlatEnv>({"pipeline_iop", NUE_GUEST_DIR_pipeline_iop "/pipeline_iop.nmp", ::module, false, {}, {}, false, Profile::iop});
}

TEST_MAIN_BEGIN
RUN(playstation);
RUN(io_processor);
TEST_MAIN_END
