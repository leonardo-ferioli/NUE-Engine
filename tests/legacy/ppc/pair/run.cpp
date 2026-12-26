#include "game.h"
#include "part.h"

#include "nue_legacy/ppc/abi_750.hpp"
#include "nue_legacy/ppc/guest.hpp"
#include "nue_test.h"
#include "pair/places.hpp"

namespace {
TEST_CASE(both) {
    nue::legacy::ArenaConfig config;
    config.alloc_begin = 0x20000000;
    config.alloc_end = 0x70000000;
    const std::unique_ptr<nue::legacy::ArenaMemory> memory = nue::legacy::ArenaMemory::create(config);
    CHECK(memory != nullptr);
    if (!memory) return;
    CHECK_EQ(memory->commit(kStack - 0x10000, 0x10000, nue::legacy::kPageReadWrite), NUE_OK);
    PPCContext* const none = nullptr;
    PPCFunctionTable table(ppc_miss(none));
    ppc_add_module(table, game_module);
    ppc_add_module(table, part_module);
    PPCContext ctx;
    ppc_clear(ctx, table);
    ctx.r1.u64 = kStack - 0x100;
    CHECK_EQ(call750<uint32_t>(ctx, memory->base(), kGame, 7u), 115u);          // (7 + 7) + 100 + 1
    CHECK_EQ(ctx.r1.u32, kStack - 0x100);
}
}  // namespace

TEST_MAIN_BEGIN
RUN(both);
TEST_MAIN_END
