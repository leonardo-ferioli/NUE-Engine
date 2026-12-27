// The interrupt of an SPU: the bits E and D of every branch to a register, the handler at address 0, SRR0, and the channels that show them.
#include "nue_test.h"
#include "nue_legacy/cell_spu/ops/control.h"
#include "nue_legacy/cell_spu/ops.h"
#include "nue_legacy/cell_spu/runtime.hpp"
#include "spu_asm.hpp"

#include <memory>
#include <vector>

using namespace nue::legacy::cell_spu;
using namespace nue::legacy::cell_spu::test;

namespace {
// An event waits from the moment that channel 1 is written until channel 2 is.
struct Machine final : SPUHost {
    bool waiting = false;
    std::vector<uint32_t> asked;                                        // the channels that came here
    uint32_t read(SPUContext&, uint32_t channel) override { asked.push_back(channel); return waiting ? 0x20 : 0; }
    void write(SPUContext&, uint32_t channel, uint32_t) override {
        asked.push_back(channel);
        if (channel == WrEventMask) waiting = true;
        if (channel == WrEventAck) waiting = false;
    }
    uint32_t count(SPUContext&, uint32_t channel) override { asked.push_back(channel); return waiting; }
    void stop(SPUContext& ctx, uint32_t) override { ctx.leave = kStopped; }
    void halt(SPUContext& ctx) override { ctx.leave = kHalted; }
    void illegal(SPUContext& ctx, uint32_t, uint32_t) override { ctx.leave = kEnded; }
    bool event_pending(SPUContext&) override { return waiting; }
};
struct Spu {
    alignas(128) uint8_t ls[kLocalStore] = {};
    SPUContext ctx{};
    Machine machine;
    Spu() { ctx.ls = ls, ctx.host = &machine; }
    SPULeave run(uint32_t from, uint64_t steps = 100000) { ctx.pc = from; ctx.leave = kStay; return interpret(ctx, steps); }
    uint32_t word(int r) const { return spu_word(ctx.r[r], 0); }
};
std::unique_ptr<Spu> make(const Assembler& a) { auto s = std::make_unique<Spu>(); a.place(s->ls); return s; }
}  // namespace

// The bits count when the branch is taken, and only then; also when it leads to the next instruction.
TEST_CASE(enable_and_disable) {
    struct Row { Op op; uint32_t condition; bool taken; };
    const Row rows[] = {{Op::bi, 0, true}, {Op::bisl, 0, true}, {Op::iret, 0, true}, {Op::biz, 0, true}, {Op::biz, 1, false}, {Op::binz, 1, true}, {Op::binz, 0, false},
                        {Op::bihz, 0xABCD0000, true}, {Op::bihz, 1, false}, {Op::bihnz, 1, true}, {Op::bihnz, 0xABCD0000, false}};
    for (const Row& row : rows) for (const uint8_t bits : {uint8_t(0), isa::kEnable, isa::kDisable}) for (const uint32_t before : {0u, 1u}) for (const uint32_t to : {0x240u, 0x104u}) {
        auto s = std::make_unique<Spu>();
        isa::Insn n;
        n.op = row.op, n.rt = 5, n.ra = 7, n.rb = bits;
        Assembler a(0x100);
        a.word(isa::encode(n));
        a.place(s->ls);
        s->ctx.r[5] = spu_from(spu_all32(row.condition)), s->ctx.r[7] = spu_from(spu_all32(to | 3));
        s->ctx.srr0 = to;
        s->ctx.interrupts = before;
        CHECK(s->run(0x100, 1) == kStay);
        CHECK_EQ(s->ctx.pc, row.taken ? to : 0x104u);
        CHECK_EQ(s->ctx.interrupts, !row.taken || !bits ? before : bits == isa::kEnable ? 1u : 0u);
        if (row.op == Op::bisl) CHECK_EQ(s->word(5), 0x104u);
    }
}

// The idiom that allows interrupts without going anywhere; an event that waits already is taken there.
TEST_CASE(taken_where_it_is_allowed) {
    Assembler a(0x0);
    a.i(Op::ai, 20, 20, 1);                                             // the handler: counts, acknowledges, goes back with interrupts allowed
    a.i(Op::rdch, 21, RdMachStat);
    a.i(Op::rdch, 22, RdSRR0);
    a.i(Op::wrch, WrEventAck, 3);
    a.enabling(Op::iret);
    a.skip_to(0x100);
    const Label next = a.label();
    a.i(Op::wrch, WrEventMask, 3);                                      // the event comes, and nothing happens yet
    a.i(Op::rdch, 10, RdMachStat);
    a.to(Op::ila, 2, next);
    a.enabling(Op::bi, 2);
    a.bind(next);
    a.i(Op::rdch, 11, RdMachStat);
    a.disabling(Op::bi, 4);
    a.stop(0);
    a.stop(0);
    auto s = make(a);
    s->ctx.r[4] = spu_from(spu_all32(a.address(next) + 12));
    CHECK(s->run(0x100) == kStopped);
    CHECK_EQ(s->word(20), 1u);                                          // once
    CHECK_EQ(s->word(21), 0u);                                          // in the handler they are forbidden
    CHECK_EQ(s->word(22), a.address(next));
    CHECK(s->word(10) == 0 && s->word(11) == 1);
    CHECK(s->ctx.interrupts == 0 && s->ctx.pc == a.address(next) + 16);
    CHECK(s->machine.asked == (std::vector<uint32_t>{WrEventMask, WrEventAck}));                                // 13 and 15 are the processor's own
}

// A loop that waits for its handler: the event comes with a channel, and is taken after it.
TEST_CASE(taken_after_a_channel) {
    Assembler a(0x0);
    a.i(Op::il, 20, 1);
    a.i(Op::wrch, WrEventAck, 3);
    a.i(Op::iret);                                                      // without E: interrupts stay forbidden
    a.skip_to(0x80);
    const Label wait = a.bound();
    a.to(Op::brz, 20, wait);
    a.stop(0);
    a.i(Op::wrch, WrEventMask, 3);
    a.stop(0);
    auto s = make(a);
    s->ctx.interrupts = 1;
    CHECK(s->run(0x88) == kStopped);
    CHECK(s->word(20) == 1 && s->ctx.interrupts == 0 && s->ctx.srr0 == 0x8C);

    s = make(a);                                                        // it is there before the loop begins: the first branch takes it
    s->ctx.interrupts = 1, s->machine.waiting = true;
    CHECK(s->run(0x80) == kStopped);
    CHECK(s->word(20) == 1 && s->ctx.srr0 == 0x80);

    s = make(a);                                                        // forbidden: the loop goes on for ever
    s->machine.waiting = true;
    CHECK(s->run(0x80, 1000) == kStay);
    CHECK(s->word(20) == 0 && s->ctx.pc == 0x80);
}

// SRR0 can be written, cut to an address of code; a program goes back to where it says.
TEST_CASE(srr0) {
    Assembler a(0x100);
    a.load(3, 0xFFF45203);
    a.i(Op::wrch, WrSRR0, 3);
    a.i(Op::rdch, 4, RdSRR0);
    a.i(Op::rchcnt, 5, WrSRR0);
    a.i(Op::iret);
    auto s = make(a);
    CHECK(s->run(0x100, 6) == kStay);
    CHECK(s->word(4) == 0x05200 && s->word(5) == 1 && s->ctx.pc == 0x05200);
    CHECK(s->machine.asked.empty());
}

TEST_MAIN_BEGIN
RUN(enable_and_disable);
RUN(taken_where_it_is_allowed);
RUN(taken_after_a_channel);
RUN(srr0);
TEST_MAIN_END
