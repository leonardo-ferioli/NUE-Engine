// The two store queues: where `pref` sends them, what arrives, and what happens between two of them.
#include "bridge_code.hpp"

using namespace nue::legacy::dreamcast;
using namespace nue::legacy::dreamcast::test;

// void send(uint32_t queue, uint32_t count, uint32_t value): fills 32 bytes with value, value + 1, ... and sends them, `count` times, each 32 bytes further on.
SH_FUNC(sub_8C012000) {
    SH_ENTER(0x8C012000)
    SH_CHECKPOINT(0x8C012000, 0)
loc_8C012002:
    SH_INNER_STORE_U32(ctx.r[4] + 0u, ctx.r[6]);
    SH_INNER_STORE_U32(ctx.r[4] + 4u, ctx.r[6] + 1u);
    SH_INNER_STORE_U32(ctx.r[4] + 8u, ctx.r[6] + 2u);
    SH_INNER_STORE_U32(ctx.r[4] + 12u, ctx.r[6] + 3u);
    SH_INNER_STORE_U32(ctx.r[4] + 16u, ctx.r[6] + 4u);
    SH_INNER_STORE_U32(ctx.r[4] + 20u, ctx.r[6] + 5u);
    SH_INNER_STORE_U32(ctx.r[4] + 24u, ctx.r[6] + 6u);
    SH_INNER_STORE_U32(ctx.r[4] + 28u, ctx.r[6] + 7u);
    ctx.cycles += 12u;
    SH_PREF(ctx.r[4], 0x8C012014)
loc_8C012014:
    ctx.r[4] += 32u;
    ctx.r[6] += 8u;
    ctx.r[5] -= 1u;
    if (ctx.r[5] != 0u) { SH_CHECKPOINT(0x8C012002, 4) goto loc_8C012002; }
    { const uint32_t target = ctx.pr; SH_RETURN(target) }
    SH_RESUME_BEGIN SH_RESUME_CASE(8C012002) SH_RESUME_CASE(8C012014) SH_RESUME_END
}
static const CodeEntry kSendEntries[] = {{0, 0x20, sub_8C012000}};
static const CodeSection kSend = {"send", 0x8C012000, 0x20, nullptr, 0, 0, 0, kSendEntries, 1, true};

static uint32_t word_of(const std::vector<uint8_t>& bytes, size_t n) { return nue::legacy::machine::load_le<uint32_t>(bytes.data() + 4 * n); }

TEST_CASE(to_a_device) {
    Console c;
    Stream accelerator;
    c->devices().add(0x10000000, 0x04000000, accelerator, "accelerator");
    c.add(kSend);
    c->set_queue_target(0, 0x10);                                  // QACR: bits 2 to 4 are address bits 26 to 28
    c->set_queue_target(1, 0x10);
    c->call<Env>(0x8C012000, 0xE1000000u, 3u, 100u);
    CHECK_EQ(accelerator.blocks.size(), size_t(3));
    CHECK_EQ(accelerator.single, 0u);                              // whole, and not word by word
    for (uint32_t i = 0; i < 3; ++i) {
        CHECK_EQ(accelerator.blocks[i].address, 0x11000000u + 32 * i);
        CHECK_EQ(accelerator.blocks[i].bytes.size(), size_t(32));
        for (uint32_t n = 0; n < 8; ++n) CHECK_EQ(word_of(accelerator.blocks[i].bytes, n), 100 + 8 * i + n);
    }
}

TEST_CASE(to_main_memory) {
    Console c;
    c.add(kSend);
    c->set_queue_target(0, 0x0C);
    c->set_queue_target(1, 0x0C);
    c->call<Env>(0x8C012000, 0xE0200000u, 4u, 0x5000u);
    for (uint32_t n = 0; n < 32; ++n) CHECK_EQ(c.word(kRam + 0x200000 + 4 * n), 0x5000u + n);
    c->call<Env>(0x8C012000, 0xE3200020u, 1u, 0x7000u);            // the last repetition of the memory
    CHECK_EQ(c.word(kRam + 0x200020), 0x7000u);
    CHECK_EQ(c.word(kRam + 0x20003C), 0x7007u);
    CHECK_EQ(c.word(kRam + 0x200040), 0x5010u);
}

TEST_CASE(each_queue_has_its_own_area) {
    Console c;
    Stream accelerator;
    c->devices().add(0x10000000, 0x04000000, accelerator, "accelerator");
    c.add(kSend);
    c->set_queue_target(0, 0x0C);
    c->set_queue_target(1, 0x10);
    c->call<Env>(0x8C012000, 0xE0300000u, 2u, 0u);
    CHECK_EQ(c.word(kRam + 0x300004), 1u);
    CHECK_EQ(accelerator.blocks.size(), size_t(1));
    CHECK_EQ(accelerator.blocks[0].address, 0x10300020u);          // address bit 5, which chose the queue, goes along
    CHECK_EQ(word_of(accelerator.blocks[0].bytes, 0), 8u);
}

// A queue that was sent stays as it is: a program sends the same one again without writing it.
TEST_CASE(sent_twice) {
    Console c;
    c->set_queue_target(1, 0x0C);
    for (uint32_t n = 0; n < 8; ++n) c.write(0xE0000020u + 4 * n, 0xAB00 + n, 4);
    nue::legacy::sh::Host& host = *c.unit;
    host.prefetch(c.ctx(), c->base(), 0xE0400020u);
    host.prefetch(c.ctx(), c->base(), 0xE0400060u);
    CHECK_EQ(c.word(kRam + 0x400020), 0xAB00u);
    CHECK_EQ(c.word(kRam + 0x40007C), 0xAB07u);
    CHECK_EQ(c.word(kRam + 0x400040), 0u);
}

// The interrupt handler asks the device how many blocks it has.
SH_FUNC(counting_handler) {
    SH_ENTER(0x8C00FA00)
    SH_STORE_U32(kSeen + 4u * SH_LOAD_U32(kHandled), SH_LOAD_U32(0xB0000000u));
    SH_STORE_U32(kHandled, SH_LOAD_U32(kHandled) + 1u);
    ctx.cycles += 20u;
    { const uint32_t target = SH_LEAVE_EXCEPTION(); SH_RETURN(target) }
    SH_RESUME_BEGIN SH_RESUME_END
}

// The end of a list raises an interrupt, and a program counts on its handler having run before it sends the next one.
TEST_CASE(an_interrupt_between_two_queues) {
    Console c;
    Stream accelerator;
    c->devices().add(0x10000000, 0x04000000, accelerator, "accelerator");
    accelerator.taken = [&] { c.bus().raise(9); };
    c.add(kSend);
    c->functions().set(kInterruptVector, counting_handler);
    c.open();
    const uint64_t begin = c.ctx().cycles;
    c->call<Env>(0x8C012000, 0xE0000000u, 4u, 0u);
    CHECK_EQ(accelerator.blocks.size(), size_t(4));
    CHECK_EQ(c.word(kHandled), 4u);
    for (uint32_t i = 0; i < 4; ++i) {
        CHECK_EQ(c.word(kSeen + 4 * i), i + 1);
        CHECK((c.lines.taken[i] == Controller::Taken{9, begin + 12 + 36 * i}));                    // at once: 12 cycles to the `pref`, 20 for the handler before, 4 to the next turn
    }
    // Blocked, it waits, and nothing of the transfer changes.
    c.lines.taken.clear();
    c.open(15);
    c->call<Env>(0x8C012000, 0xE0000000u, 2u, 0u);
    CHECK_EQ(accelerator.blocks.size(), size_t(6));
    CHECK(c.lines.taken.empty());
    CHECK_EQ(c.lines.waiting, 1u << 9);
}

TEST_MAIN_BEGIN
RUN(to_a_device);
RUN(to_main_memory);
RUN(each_queue_has_its_own_area);
RUN(sent_twice);
RUN(an_interrupt_between_two_queues);
TEST_MAIN_END
