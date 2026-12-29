// When an interrupt is taken, which one, and what the handler and the interrupted code see. The handlers are host functions.
#pragma once
#include "interrupts/board.hpp"
#include "nue_test.h"

#include <algorithm>

namespace nue::legacy::dol::test {

TEST_CASE(taken_when_allowed) {
    Board b;
    Guest& g = *b.guest;
    b.raise(24);
    CHECK_EQ(g.interrupt_cause(), 1u << 8);
    CHECK_EQ(g.context().downcount, 1);                         // the next loop looks
    poll(g);
    g.wait();
    CHECK(b.served.empty());                                    // EE is off
    mtmsr(g, 0xA032);
    CHECK(b.served.size() == 1 && b.served[0].number == 24 && b.served[0].context == kContext);
    CHECK_EQ(b.served[0].msr & 0x8002, 0u);                     // the handler runs with EE off
    CHECK_EQ(b.served[0].msr & 0x30, 0x30u);
    CHECK(g.context().msr == 0xA032 && !g.in_interrupt());
    poll(g);
    CHECK_EQ(b.served.size(), 1u);                              // acknowledged
    b.raise(21);
    CHECK_EQ(b.served.size(), 1u);                              // not in the middle of whatever raised it
    poll(g);
    CHECK_EQ(b.served.size(), 2u);
    b.raise(20);
    g.wait();                                                   // does not wait first
    CHECK(b.served.size() == 3 && b.served[2].number == 20);

    g.set_interrupt_mask(0x7FFF & ~(1u << 8));                  // the processor interface keeps the line back
    b.raise(24);
    poll(g);
    CHECK(b.served.size() == 3 && g.interrupt_cause() == 1u << 8);
    g.set_interrupt_mask(0x7FFF);
    CHECK_EQ(g.context().downcount, 1);
    poll(g);
    CHECK_EQ(b.served.size(), 4u);
    b.raise(24);
    g.interrupts().set(Interrupt::Video, false);                // gone before anybody looked
    poll(g);
    CHECK_EQ(b.served.size(), 4u);
}

TEST_CASE(numbers_and_their_order) {
    for (const bool wii : {false, true}) {
        Board b(wii);
        Guest& g = *b.guest;
        mtmsr(g, 0xA032);
        for (uint32_t n = 0; n < 28; ++n) {                     // one at a time
            b.raise(n);
            poll(g);
            CHECK(b.served.size() == n + 1 && b.served.back().number == n && g.interrupt_cause() == 0);
        }
        b.served.clear();
        for (uint32_t n = 0; n < 28; ++n) b.raise(n);           // and all of them at once
        poll(g);
        CHECK(b.numbers() == (std::vector<uint32_t>{23, 25, 0, 1, 2, 3, 4, 22, 24, 27, 18, 19, 26, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 20, 21, 5, 17}));
        CHECK_EQ(g.interrupt_cause(), 0u);
    }
}

TEST_CASE(masks_and_missing_handlers) {
    Board b;
    Guest& g = *b.guest;
    mtmsr(g, 0xA032);
    put(g, 0x800000C4, 0x80000000u >> 24);                      // the program's own two masks, by number
    put(g, 0x800000C8, 0x80000000u >> 7);
    b.raise(24);
    b.raise(7);
    b.raise(17);
    poll(g);
    CHECK(b.numbers() == (std::vector<uint32_t>{17}));
    put(g, 0x800000C4, 0);
    poll(g);
    put(g, 0x800000C8, 0);
    poll(g);
    CHECK(b.numbers() == (std::vector<uint32_t>{17, 24, 7}));

    put(g, kHandlers + 4 * 21, 0);
    b.raise(21);
    b.raise(17);                                                // behind it in the order
    poll(g);
    poll(g);
    CHECK(b.numbers() == (std::vector<uint32_t>{17, 24, 7, 17}));
    CHECK_EQ(g.interrupt_cause(), 1u << 2);                     // nobody acknowledged it
    const uint64_t before = g.clock().now();
    g.wait();                                                   // and it does not keep the guest from waiting
    CHECK(g.clock().now() > before);
    put(g, kHandlers + 4 * 21, kHandlerCode);
    poll(g);
    CHECK(b.served.size() == 5 && b.served.back().number == 21);

    // A handler that acknowledges nothing is called again, but the interrupted code gets on.
    b.during = [](Board& board, ppc::PPCContext750&) { board.raise(24); };
    b.served.clear();
    b.raise(24);
    poll(g);
    CHECK(b.served.size() > 1 && b.served.size() < 1000);
    b.during = nullptr;
    poll(g);
    CHECK_EQ(g.interrupt_cause(), 0u);
}

TEST_CASE(registers_come_back) {
    Board b;
    Guest& g = *b.guest;
    ppc::PPCContext750& c = g.context();
    c.msr = 0xA032;
    for (uint32_t n = 0; n < 32; ++n) {
        if (n != 1) c.r[n].u64 = 0x1000 + n;
        c.f[n].f64 = n + 0.25;
        c.f[n].ps1 = n + 0.5;
    }
    for (uint32_t q = 0; q < 8; ++q) c.gqr[q] = 0x70000 + q;
    c.lr = 0x80005678;
    c.ctr.u64 = 99;
    c.xer.set(0x20000005);
    c.cr0.set(4);
    c.cr3.set(9);
    c.cr7.set(2);
    c.reserved_bytes = 4;
    const uint32_t stack = c.r1.u32;
    int in_memory_wrong = 0;
    uint32_t state = 0;
    b.during = [&](Board&, ppc::PPCContext750& in) {
        for (uint32_t n = 0; n < 32; ++n) in_memory_wrong += get(g, kContext + 4 * n) != (n == 1 ? stack : 0x1000 + n);
        in_memory_wrong += get(g, kContext + 0x80) != 0x40090002;
        in_memory_wrong += get(g, kContext + 0x84) != 0x80005678 || get(g, kContext + 0x88) != 99 || get(g, kContext + 0x8C) != 0x20000005;
        in_memory_wrong += get(g, kContext + 0x19C) != 0xA032 || get(g, kContext + 0x1A8) != 0x70001 || get(g, kContext + 0x1C0) != 0x70007;
        state = get(g, kContext + 0x1A0) & 0xFFFF;
        in_memory_wrong += in.r1.u32 >= stack || in.r2.u32 != 0x1002 || in.r13.u32 != 0x100D;       // below the interrupted code, with the program's small data
    };
    put(g, kContext + 0x1A0, 0x00050001);
    b.raise(24);
    poll(g);
    CHECK_EQ(b.served.size(), 1u);
    CHECK_EQ(in_memory_wrong, 0);
    CHECK_EQ(state, 3u);                                        // saved by an exception, and the bit that was there
    CHECK_EQ(get(g, kContext + 0x1A0), 0x00050001u);
    int wrong = 0;
    for (uint32_t n = 0; n < 32; ++n) wrong += c.r[n].u32 != (n == 1 ? stack : 0x1000 + n) || c.f[n].f64 != n + 0.25 || c.f[n].ps1 != n + 0.5;
    for (uint32_t q = 0; q < 8; ++q) wrong += c.gqr[q] != 0x70000 + q;
    CHECK_EQ(wrong, 0);
    CHECK(c.lr == 0x80005678 && c.ctr.u32 == 99 && c.xer.get() == 0x20000005 && c.cr0.get() == 4 && c.cr3.get() == 9 && c.cr7.get() == 2 && c.msr == 0xA032);
    CHECK_EQ(c.reserved_bytes, 0u);
}

TEST_CASE(not_inside_one_another) {
    Board b;
    Guest& g = *b.guest;
    mtmsr(g, 0xA032);
    int depth = 0, deepest = 0;
    b.during = [&](Board& board, ppc::PPCContext750& ctx) {
        deepest = std::max(deepest, ++depth);
        CHECK(board.guest->in_interrupt());
        if (board.served.size() == 1) {
            board.raise(24);
            poll(*board.guest);                                 // a loop in the handler: events go on, interrupts wait
            mtmsr(*board.guest, ctx.msr | 0x8000);              // it allows them, but the registers of the interrupted code are in the current context
        }
        --depth;
    };
    b.raise(21);
    poll(g);
    CHECK(b.numbers() == (std::vector<uint32_t>{21, 24}));
    CHECK_EQ(deepest, 1);

    // With a context of its own a handler may be interrupted, as on the console.
    b.served.clear();
    b.during = [&](Board& board, ppc::PPCContext750& ctx) {
        deepest = std::max(deepest, ++depth);
        if (board.served.size() == 1) {
            put(*board.guest, kContextPointer, kOtherContext);
            board.raise(24);
            mtmsr(*board.guest, ctx.msr | 0x8000);
            CHECK(board.served.size() == 2 && board.guest->in_interrupt());
            mtmsr(*board.guest, ctx.msr & ~0x8000u);
            put(*board.guest, kContextPointer, kContext);
        }
        --depth;
    };
    b.raise(21);
    poll(g);
    CHECK(b.numbers() == (std::vector<uint32_t>{21, 24}) && b.served[1].context == kOtherContext);
    CHECK_EQ(deepest, 2);
    CHECK(!g.in_interrupt() && g.context().msr == 0xA032);
}

TEST_CASE(decrementer) {
    Board b(false, 200);                                        // 100 ticks a poll
    Guest& g = *b.guest;
    put(g, kExceptions + 4 * 8, kHandlerCode);
    mtmsr(g, 0xA032);
    mtspr(g, 22, 150);
    poll(g);
    CHECK(b.served.empty());
    poll(g);
    CHECK(b.served.size() == 1 && b.served[0].number == 8 && b.served[0].context == kContext && !(b.served[0].msr & 0x8000));
    poll(g);
    CHECK_EQ(b.served.size(), 1u);                              // once
    mtmsr(g, 0x2032);
    mtspr(g, 22, 50);
    poll(g);
    mtspr(g, 22, 0x7FFFFFFF);                                   // a new value does not call back what has passed
    poll(g);
    CHECK_EQ(b.served.size(), 1u);
    mtmsr(g, 0xA032);
    CHECK_EQ(b.served.size(), 2u);
    mtspr(g, 22, 0x80000000);                                   // the program turns the highest bit itself
    poll(g);
    CHECK_EQ(b.served.size(), 3u);
    mtspr(g, 22, 1000000);
    g.wait();                                                   // jumps to it
    CHECK_EQ(b.served.size(), 4u);
    // Together with an interrupt: that one first.
    mtspr(g, 22, 0);
    b.raise(24);
    poll(g);
    CHECK(b.served.size() == 6 && b.served[4].number == 24 && b.served[5].number == 8);
    put(g, kExceptions + 4 * 8, 0);                             // without a handler it stays
    mtspr(g, 22, 0);
    poll(g);
    CHECK_EQ(b.served.size(), 6u);
    put(g, kExceptions + 4 * 8, kHandlerCode);
    poll(g);
    CHECK_EQ(b.served.size(), 7u);
}

}  // namespace nue::legacy::dol::test
