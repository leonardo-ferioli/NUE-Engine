// What the package of the guest's threads relies on: its calls around a handler, the way back to interrupted code through its context, the end of a program in the middle.
#pragma once
#include "guest_impl.hpp"
#include "interrupts/board.hpp"
#include "nue_legacy/ppc/fiber.hpp"
#include "nue_test.h"

namespace nue::legacy::dol::test {

inline bridge::GuestImpl& inside(Guest& g) { return static_cast<bridge::GuestImpl&>(g); }

struct NotedThreads : bridge::Threads {
    explicit NotedThreads(std::string& to) : text(to) {}
    std::string& text;
    std::function<void()> scheduler;
    void lock(bool locked) override { text += locked ? "lock " : "unlock "; }
    void reschedule() override { text += "reschedule "; if (scheduler) scheduler(); }
    void polled(bool took) override { text += took ? "took " : "polled "; }
    void leave() override { text += "leave "; }
};

TEST_CASE(calls_of_the_scheduler) {
    Board b;
    Guest& g = *b.guest;
    std::string text;
    inside(g).set_threads(std::make_unique<NotedThreads>(text));
    mtmsr(g, 0xA032);
    b.during = [&](Board&, ppc::PPCContext750&) { text += "handler "; };
    poll(g);
    b.raise(24);
    poll(g);
    CHECK_STR(text.c_str(), "polled lock handler unlock reschedule took ");
    text.clear();
    put(g, kExceptions + 4 * 8, kHandlerCode);                  // the SDK's handler of the decrementer goes to the scheduler itself
    mtspr(g, 22, 0);
    poll(g);
    CHECK_STR(text.c_str(), "handler took ");
}

// A handler that does not return but loads its own context, as the SDK's one of the decrementer does.
TEST_CASE(back_through_the_context) {
    Board b;
    Guest& g = *b.guest;
    ppc::PPCContext750& c = g.context();
    c.msr = 0xA032;
    c.r3.u64 = 33;
    c.r31.u64 = 3131;
    c.f1.f64 = 1.25;
    c.lr = 0x80001234;
    int before = 0, after = 0;
    b.during = [&](Board& board, ppc::PPCContext750& ctx) {
        ++before;
        CHECK(ppc::ppc_can_resume(ctx, kContext));
        Board::spoil(ctx);
        inside(*board.guest).exception_left();
        ppc::ppc_resume(ctx, kContext);
        ++after;
    };
    put(g, kExceptions + 4 * 8, kHandlerCode);
    mtspr(g, 22, 0);
    b.raise(24);
    poll(g);
    CHECK(before == 2 && after == 0 && b.served.size() == 2);
    CHECK(c.r3.u32 == 33 && c.r31.u32 == 3131 && c.f1.f64 == 1.25 && c.lr == 0x80001234 && c.msr == 0xA032);
    CHECK(!g.in_interrupt() && !ppc::ppc_can_resume(c, kContext));
    CHECK_EQ(get(g, kContext + 0x1A0) & 2, 0u);
}

// The scheduler goes to another thread out of an interrupt, that one is interrupted itself, and the first comes back when its context is loaded.
struct TwoStacks {
    Board& board;
    ppc::HostFiber *first = nullptr, *second = nullptr;
    int turns = 0;
    std::vector<uint32_t> seen{};
};
inline void second_thread(void* argument) {
    TwoStacks& t = *static_cast<TwoStacks*>(argument);
    Guest& g = *t.board.guest;
    for (;;) {
        Board::spoil(g.context());
        g.context().r1.u64 = 0x80700000 - uint32_t(t.turns) * 0x100;
        g.context().msr = 0xA032;
        t.seen.push_back(g.in_interrupt());
        t.board.raise(21);                                      // in this thread nothing is being served
        poll(g);
        t.seen.push_back(t.board.served.back().number);
        t.seen.push_back(t.board.served.back().context);
        ++t.turns;
        put(g, kContextPointer, kContext);
        ppc::fiber_switch(t.second, t.first);
    }
}
TEST_CASE(another_thread_in_between) {
    Board b;
    Guest& g = *b.guest;
    ppc::PPCContext750& c = g.context();
    TwoStacks t{b};
    t.first = ppc::fiber_from_thread();
    CHECK(t.first != nullptr);
    t.second = ppc::fiber_create(256 * 1024, &second_thread, &t);
    CHECK(t.second != nullptr);
    if (!t.first || !t.second) return;
    std::string text;
    auto threads = std::make_unique<NotedThreads>(text);
    threads->scheduler = [&] {
        if (g.context().r1.u32 < 0x81000000) return;            // the second thread's interrupts change nothing
        inside(g).exception_left();
        put(g, kContextPointer, kOtherContext);
        ppc::fiber_switch(t.first, t.second);
        ppc::ppc_resume(g.context(), kContext);                 // back, because somebody loaded this one
    };
    inside(g).set_threads(std::move(threads));
    c.msr = 0xA032;
    for (int turn = 0; turn < 100; ++turn) {
        c.r14.u64 = 1400 + uint32_t(turn);
        c.f14.f64 = turn + 0.5;
        b.raise(24);
        poll(g);
        CHECK(c.r14.u32 == 1400u + uint32_t(turn) && c.f14.f64 == turn + 0.5 && c.msr == 0xA032 && !g.in_interrupt());
    }
    CHECK_EQ(t.turns, 100);
    int wrong = 0;
    for (size_t n = 0; n < t.seen.size(); n += 3) wrong += t.seen[n] != 0 || t.seen[n + 1] != 21 || t.seen[n + 2] != kOtherContext;
    CHECK_EQ(wrong, 0);
    CHECK_EQ(b.served.size(), 200u);
    inside(g).set_threads(nullptr);
    ppc::fiber_destroy(t.second);
    ppc::fiber_end_thread(t.first);
}

inline void loop_with_interrupts(ppc::PPCContext750& ctx, uint8_t* base) {
    ctx.msr |= 0x8000;
    for (;;) ctx.hooks->poll(ctx, base);
}
TEST_CASE(stop_inside_a_handler) {
    Board b;
    Guest& g = *b.guest;
    std::string text;
    inside(g).set_threads(std::make_unique<NotedThreads>(text));
    g.replace(0x80003100, &loop_with_interrupts);
    b.during = [&](Board& board, ppc::PPCContext750& ctx) {
        board.guest->stop();
        for (;;) ctx.hooks->poll(ctx, board.guest->base());     // it would wait here for ever
    };
    b.raise(24);
    g.start(0x80003100);
    CHECK_EQ(b.served.size(), 1u);
    CHECK_STR(text.c_str(), "lock leave ");
    CHECK(!g.in_interrupt() && !ppc::ppc_can_resume(g.context(), kContext));
    b.during = [&](Board& board, ppc::PPCContext750&) { if (board.served.size() == 3) board.guest->stop(); };
    b.raise(24);
    g.clock().after(500, [&] { b.raise(21); });
    g.start(0x80003100);                                        // and it can begin again
    CHECK_EQ(b.served.size(), 3u);
}

}  // namespace nue::legacy::dol::test
