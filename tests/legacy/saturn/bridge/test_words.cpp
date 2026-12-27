// The words of generated code over the Saturn's memory: big-endian, two work memories, each directly in two views, everything else through the bridge.
#define SH_PROFILE ::nue::legacy::sh::Profile::sh2
#include "nue_legacy/saturn/bridge/recomp.h"
#include "nue_legacy/sh/recomp.h"

#include "nue_test.h"

#include <vector>

namespace {
class Recorder final : public Host {
public:
    std::vector<uint32_t> accesses;
    void run(Context&, uint8_t*, uint32_t) override {}
    void checkpoint(Context&, uint8_t*) override {}
    void sleep(Context&, uint8_t*) override {}
    uint64_t read(Context&, uint32_t address, unsigned) override { accesses.push_back(address); return 0; }
    void write(Context&, uint32_t address, uint64_t, unsigned) override { accesses.push_back(address); }
};
using nue::legacy::saturn::Memory;
}  // namespace

SH_FUNC(sub_06004000) {
    SH_ENTER(0x06004000)
    SH_STORE_U32(0x06000010u, 0x11223344u);
    ctx.r[0] = SH_LOAD_U16(0x26000012u);                           // past the cache: the same bytes
    SH_STORE_U8(0x00200000u, 0x55u);
    ctx.r[1] = SH_RAM_LOAD_U8(0x20200000u);
    SH_STORE_U32(0x25F80000u, 0u);                                 // VDP2
    ctx.r[2] = SH_LOAD_U32(0x06100010u);                           // the repetition of the high memory: the bridge's
    ctx.r[3] = SH_INNER_LOAD_U16(0xC0000002u);
    SH_IDLE(0x0600400C, 7)
loc_0600400C:
    { const uint32_t target = ctx.pr; SH_RETURN(target) }
    SH_RESUME_BEGIN SH_RESUME_CASE(0600400C) SH_RESUME_END
}

TEST_CASE(where_accesses_go) {
    std::vector<uint8_t> memory(0x06000100);                       // the arena keeps these addresses apart; here they are far enough from each other in one block
    alignas(16) uint8_t scratch[0x1000] = {0, 0, 0x12, 0x34};
    Recorder host;
    Context ctx;
    ctx.host = &host;
    ctx.scratch = scratch;
    ctx.pc = 0x06004000;
    ctx.pr = 0x1234;
    ctx.yield_at = 100;
    sub_06004000(ctx, memory.data());
    CHECK_EQ(ctx.pc, 0x1234u);
    CHECK_EQ(int(memory[0x06000010]), 0x11);
    CHECK_EQ(ctx.r[0], 0x3344u);
    CHECK_EQ(ctx.r[1], 0x55u);
    CHECK_EQ(int(memory[0x00200000]), 0x55);
    CHECK_EQ(ctx.r[3], 0x1234u);
    CHECK_EQ(host.accesses.size(), size_t(2));
    CHECK_EQ(host.accesses[0], 0x25F80000u);
    CHECK_EQ(host.accesses[1], 0x06100010u);
    CHECK_EQ(ctx.cycles, uint64_t(107));                           // the time went to the next event at once
}

TEST_CASE(what_is_direct) {
    CHECK(Memory::direct(0x06000000) && Memory::direct(0x060FFFFF) && Memory::direct(0x260FFFFF) && Memory::direct(0x00200000) && Memory::direct(0x202FFFFF));
    CHECK(!Memory::direct(0x06100000) && !Memory::direct(0x00300000) && !Memory::direct(0x46000000) && !Memory::direct(0x05E00000) && !Memory::direct(0xFFFFFE92) && !Memory::direct(0));
    CHECK_EQ(Memory::offset(0x26004000), 0x06004000u);
}

TEST_MAIN_BEGIN
RUN(where_accesses_go);
RUN(what_is_direct);
TEST_MAIN_END
