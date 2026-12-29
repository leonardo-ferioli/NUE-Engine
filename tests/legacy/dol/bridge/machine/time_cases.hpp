// The clock in both modes, the time base, the decrementer's counting, start, stop and wait.
#pragma once
#include "machine/fakes.hpp"
#include "nue_test.h"

#include <atomic>
#include <chrono>
#include <thread>

namespace nue::legacy::dol::test {

TEST_CASE(stepped_time) {
    const auto guest = make_guest(false, false, 64);
    Guest& g = *guest;
    Clock& c = g.clock();
    CHECK_EQ(c.now(), 0u);
    poll(g);
    CHECK_EQ(c.now(), 32u);                                     // half a tick for each branch of the budget
    CHECK_EQ(g.context().downcount, 64);
    std::vector<int> order;
    std::vector<uint64_t> times;
    const auto note = [&](int n) { return [&, n] { order.push_back(n); times.push_back(c.now()); }; };
    c.at(60, note(3));
    c.at(50, [&] { note(1)(); c.after(5, note(2)); });
    c.at(60, note(4));
    c.at(5, note(0));                                           // the time is over: at the next opportunity
    const Clock::Event never = c.at(52, note(99));
    c.cancel(never);
    c.cancel(0);
    c.at(65, note(5));
    CHECK(order.empty());
    poll(g);
    CHECK(order == (std::vector<int>{0, 1, 2, 3, 4}));
    CHECK(times == (std::vector<uint64_t>{32, 50, 55, 60, 60}));        // each event sees its own time
    CHECK_EQ(c.now(), 64u);
    c.cancel(0);

    g.wait();                                                   // jumps to the event
    CHECK(order.back() == 5 && c.now() == 65);
    c.at(1000000, note(6));
    g.wait();
    CHECK(order.back() == 6 && c.now() == 1000000);
    g.wait();                                                   // nothing is there: one step, and a line in the log
    CHECK_EQ(c.now(), 1000032u);

    const uint64_t first = g.context().hooks->timebase(g.context()), second = g.context().hooks->timebase(g.context());
    CHECK(first == 1000033 && second == 1000034);               // two readings differ
    CHECK_EQ(c.microseconds(1000), 40500u);
}

TEST_CASE(time_base_and_decrementer) {
    const auto guest = make_guest(false, false, 200);           // 100 ticks a poll
    Guest& g = *guest;
    const auto time = [&] { return g.context().hooks->timebase(g.context()); };
    mtspr(g, 285, 5);
    mtspr(g, 284, 0x80000000);
    CHECK_EQ(time(), 0x580000001u);
    mtspr(g, 285, 7);                                           // the low half stays
    CHECK_EQ(time(), 0x780000002u);
    const uint64_t before = g.clock().now();
    CHECK_EQ(before, 2u);                                       // the devices' clock knows nothing of it

    CHECK_EQ(mfspr(g, 22) >> 31, 1u);                           // nobody has set it: it does not pass zero by accident
    mtspr(g, 22, 150);
    CHECK_EQ(mfspr(g, 22), 150u);
    poll(g);
    CHECK_EQ(mfspr(g, 22), 50u);
    poll(g);
    CHECK_EQ(mfspr(g, 22), uint32_t(-50));                      // and goes on below zero
}

// Host functions as programs.
inline std::atomic<bool> g_go;
inline int g_turns;
inline void count_forever(ppc::PPCContext750& ctx, uint8_t* base) {
    for (g_turns = 0;; ++g_turns) ctx.hooks->poll(ctx, base);
}
inline void wait_for_go(ppc::PPCContext750& ctx, uint8_t*) {
    for (g_turns = 0; !g_go; ++g_turns) guest_of(ctx).wait();
}

TEST_CASE(start_and_stop) {
    const auto guest = make_guest();
    Guest& g = *guest;
    g.replace(0x80003100, &count_forever);
    g.replace(0x80003200, &wait_for_go);
    g.clock().at(1000, [&] { g.stop(); });
    g.start(0x80003100);
    CHECK_EQ(g_turns, 31);                                      // the 32nd poll reaches 1024
    g.stop();                                                   // before the start: the next one ends at its first poll
    g.start(0x80003100);
    CHECK_EQ(g_turns, 0);
    g_go = false;
    g.clock().at(5000, [] { g_go = true; });
    g.start(0x80003200);                                        // comes back by itself
    CHECK(g_turns == 1 && g_go);

    std::thread other([&] { std::this_thread::sleep_for(std::chrono::milliseconds(20)); g.stop(); });
    g.start(0x80003100);
    other.join();
    CHECK(g_turns > 0);
}

TEST_CASE(real_time) {
    const auto guest = make_guest(false, true);
    Guest& g = *guest;
    Clock& c = g.clock();
    uint64_t last = c.now();
    int backwards = 0;
    for (int n = 0; n < 20000; ++n) {
        const uint64_t now = c.now();
        backwards += now < last;
        last = now;
    }
    CHECK_EQ(backwards, 0);

    const uint64_t begin = c.now(), wanted = begin + c.microseconds(12000);
    const auto host = std::chrono::steady_clock::now();
    uint64_t ran = 0;
    c.at(wanted, [&] { ran = c.now(); });
    for (int n = 0; n < 1000 && !ran; ++n) g.wait();
    const auto passed = std::chrono::steady_clock::now() - host;
    CHECK(ran >= wanted);
    CHECK(passed >= std::chrono::milliseconds(11));             // it slept, and did not jump
    const auto short_wait = std::chrono::steady_clock::now();
    g.wait();                                                   // with nothing to wait for it comes back soon: the guest has a loop around it
    CHECK(std::chrono::steady_clock::now() - short_wait < std::chrono::seconds(1));

    // Another thread ends a wait, and events that it adds run on the guest's.
    g.replace(0x80003200, &wait_for_go);
    g_go = false;
    const auto guests_thread = std::this_thread::get_id();
    bool on_it = false;
    std::thread other([&] {
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
        c.after(0, [&] { on_it = std::this_thread::get_id() == guests_thread; g_go = true; });
    });
    c.after(c.rate() * 60, [] {});                              // a minute: far away
    g.start(0x80003200);
    other.join();
    CHECK(on_it);

    std::thread stopper([&] { std::this_thread::sleep_for(std::chrono::milliseconds(10)); g.stop(); });
    g_go = false;
    g.start(0x80003200);
    stopper.join();
    CHECK(!g_go);
}

}  // namespace nue::legacy::dol::test
