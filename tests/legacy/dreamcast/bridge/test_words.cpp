// The words of generated code over the Dreamcast's memory: every form compiles for this console, main memory is reached directly in the view that programs use, and everything else goes where it belongs.
#define SH_PROFILE ::nue::legacy::sh::Profile::sh4
#include "nue_legacy/dreamcast/bridge/recomp.h"
#include "nue_legacy/sh/recomp.h"

#include "nue_test.h"

#include <vector>

using nue::legacy::dreamcast::kRam;

namespace {
class Recorder final : public Host {
public:
    std::vector<uint64_t> accesses;                                // address, then the value written or 0
    std::vector<uint32_t> sent;                                    // store queues
    std::vector<uint32_t> checkpoints;                             // the address the code goes on from
    void run(Context&, uint8_t*, uint32_t) override {}
    void checkpoint(Context& ctx, uint8_t*) override { checkpoints.push_back(ctx.pc); }
    void sleep(Context&, uint8_t*) override {}
    uint64_t read(Context&, uint32_t address, unsigned bytes) override { accesses.push_back(address); return 0x1122334455667788ull >> (64 - 8 * bytes); }
    void write(Context&, uint32_t address, uint64_t value, unsigned) override { accesses.push_back(uint64_t(address) << 32 | uint32_t(value)); }
    void prefetch(Context&, uint8_t*, uint32_t address) override { sent.push_back(address); }
};
}  // namespace

// One of each, as the tool would write them.
SH_FUNC(sub_8C010000) {
    SH_ENTER(0x8C010000)
    ctx.r[0] = SH_LOAD_U32(kRam);
    SH_STORE_U16(kRam + 4, ctx.r[0]);
    SH_RAM_STORE_U8(kRam + 6, 0x77);
    ctx.r[1] = SH_RAM_LOAD_U16(kRam + 6);
    ctx.r[2] = SH_LOAD_U16(0xA05F6900u);                           // Holly: a device
    SH_STORE_U32(0xAC000000u, 5u);                                 // main memory through another view: the bridge folds it
    SH_INNER_STORE_U32(0xE0000024u, 0xCAFEu);                      // the second store queue
    ctx.r[3] = SH_INNER_LOAD_U32(0x7C002008u);                     // the cache as memory: its second bank
    ctx.t = SH_TAS(kRam + 8);
    SH_CACHE(ctx.r[4], write_back);
    SH_PREF(0xE0000020u, 0x8C010014)
loc_8C010014:
    SH_WRITE_SR(SH_READ_SR() & ~kSrMask);
    SH_SR_WRITTEN(0x8C010016)
loc_8C010016:
    SH_WRITE_FPSCR(0x00040001u);
    SH_WRITE_FPSCR(0u);
    SH_PREF(kRam, 0x8C01001A)                                      // a hint: nothing happens
    ctx.yield_at = ~uint64_t(0);
    { const uint32_t target = ctx.pr; SH_WRITE_SR(SH_READ_SR()); SH_SR_WRITTEN_SLOT() SH_PREF_SLOT(0xE0000000u) SH_RETURN(target) }
    SH_RESUME_BEGIN SH_RESUME_CASE(8C010014) SH_RESUME_CASE(8C010016) SH_RESUME_END
}

TEST_CASE(where_accesses_go) {
    std::vector<uint8_t> memory(0x100);
    uint8_t* base = memory.data() - kRam;                          // guest address 0, as the arena gives it. Only addresses of main memory are used with it
    alignas(16) uint8_t scratch[0x2000] = {};
    scratch[0x1008] = 0x42;
    Recorder host;
    Context ctx;
    ctx.host = &host;
    ctx.scratch = scratch;
    ctx.pc = 0x8C010000;
    ctx.pr = 0x1234;
    memory[0] = 0x44;
    memory[1] = 0x33;
    sub_8C010000(ctx, base);
    CHECK_EQ(ctx.pc, 0x1234u);
    CHECK_EQ(ctx.r[0], 0x3344u);
    CHECK_EQ(int(memory[4]), 0x44);
    CHECK_EQ(ctx.r[1], 0x77u);
    CHECK_EQ(ctx.r[2], 0x1122u);
    CHECK_EQ(ctx.r[3], 0x42u);
    CHECK_EQ(ctx.sq[9], 0xCAFEu);
    CHECK_EQ(ctx.t, 1u);
    CHECK_EQ(int(memory[8]), 0x80);
    CHECK_EQ(host.accesses.size(), size_t(2));
    CHECK_EQ(host.accesses[0], uint64_t(0xA05F6900));
    CHECK_EQ(host.accesses[1], uint64_t(0xAC000000) << 32 | 5);
    CHECK_EQ(host.sent.size(), size_t(2));
    CHECK_EQ(host.sent[0], 0xE0000020u);
    CHECK_EQ(host.sent[1], 0xE0000000u);
    CHECK_EQ(host.checkpoints.size(), size_t(2));                  // after the queue that was sent and after the write of SR; none in the delay slot
    CHECK_EQ(host.checkpoints[0], 0x8C010014u);
    CHECK_EQ(host.checkpoints[1], 0x8C010016u);
    CHECK_EQ(ctx.yield_at, uint64_t(0));
    CHECK_EQ(ops::status::read_sr(ctx), 1u);
}

TEST_CASE(views_of_the_same_code) {
    FunctionTable table(SH_MEMORY::code_mask);
    Context ctx;
    table.attach(ctx);
    table.set(0x8C010000, sub_8C010000);
    CHECK(SH_LOOKUP(0x8C010000u) == sub_8C010000);
    CHECK(SH_LOOKUP(0xAC010000u) == sub_8C010000);
    CHECK(SH_LOOKUP(0x0C010000u) == sub_8C010000);
    CHECK(SH_LOOKUP(0x8C010002u) == &missing_function);
}

TEST_MAIN_BEGIN
RUN(where_accesses_go);
RUN(views_of_the_same_code);
TEST_MAIN_END
