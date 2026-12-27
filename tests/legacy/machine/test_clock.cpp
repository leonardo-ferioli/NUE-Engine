// Guest time: events in order, the deadline of the running processor, two processors that take turns.
#include "nue_legacy/machine/clock.hpp"
#include "nue_legacy/machine/float_scope.hpp"
#include "nue_test.h"

#include <string>

using namespace nue::legacy::machine;

TEST_CASE(events_run_in_order) {
    Clock clock;
    std::string order;
    Event a([&](uint64_t) { order += 'a'; }), b([&](uint64_t) { order += 'b'; }), c([&](uint64_t when) { order += 'c'; CHECK_EQ(when, uint64_t(30)); });
    clock.at(c, 30);
    clock.at(a, 20);
    clock.at(b, 20);                                               // the same time: in the order they were armed
    CHECK_EQ(clock.next(), uint64_t(20));
    clock.spend(25);
    CHECK_EQ(clock.service(), uint64_t(30));
    CHECK(order == "ab");
    CHECK(clock.skip());
    CHECK(order == "abc");
    CHECK_EQ(clock.now(), uint64_t(30));
    CHECK(!clock.skip());
    CHECK_EQ(clock.next(), UINT64_MAX);
}

TEST_CASE(an_event_arms_itself_and_moves) {
    Clock clock;
    unsigned ticks = 0;
    Event tick([&](uint64_t when) { ++ticks; clock.at(tick, when + 10); });
    clock.at(tick, 10);
    clock.spend(35);
    clock.service();
    CHECK_EQ(ticks, 3u);
    CHECK_EQ(tick.when(), uint64_t(40));
    clock.at(tick, 100);                                           // moved
    CHECK_EQ(clock.next(), uint64_t(100));
    clock.cancel(tick);
    CHECK(!tick.armed());
    CHECK_EQ(clock.next(), UINT64_MAX);
}

TEST_CASE(the_deadline_is_the_first_event) {
    Clock clock;
    uint64_t now = 0, deadline = 0;
    clock.follow(&now, &deadline);
    Event far([](uint64_t) {}), near([](uint64_t) {});
    clock.at(far, 1000);
    clock.service();
    CHECK_EQ(deadline, uint64_t(1000));
    clock.at(near, 50);                                            // the running code comes back sooner
    CHECK_EQ(deadline, uint64_t(50));
    clock.attention();
    CHECK_EQ(deadline, uint64_t(0));
    CHECK_EQ(clock.now(), uint64_t(0));
    clock.cancel(far);
    clock.cancel(near);
}

TEST_CASE(two_processors_take_turns) {
    Clock clock;
    uint64_t master = 0, slave = 0, master_deadline = 0, slave_deadline = 0;
    clock.follow(&master, &master_deadline);
    master = 200;
    CHECK_EQ(clock.now(), uint64_t(200));
    clock.follow(&slave, &slave_deadline);
    slave = 120;                                                   // behind: devices do not see time go back
    CHECK_EQ(clock.now(), uint64_t(200));
    slave = 210;
    CHECK_EQ(clock.now(), uint64_t(210));
    clock.follow(&master, &master_deadline);
    CHECK_EQ(clock.now(), uint64_t(210));
    master = 250;
    CHECK_EQ(clock.now(), uint64_t(250));
}

TEST_CASE(host_rounding_comes_back) {
    using Scope = HostFloatScope;
    const uint64_t before = Scope::read();
    Scope::write(before | Scope::kModes);
    const uint64_t guest = Scope::read();
    { Scope usual; CHECK_EQ(Scope::read() & Scope::kModes, uint64_t(0)); }
    CHECK_EQ(Scope::read(), guest);
    Scope::write(before);
}

TEST_MAIN_BEGIN
RUN(events_run_in_order);
RUN(an_event_arms_itself_and_moves);
RUN(the_deadline_is_the_first_event);
RUN(two_processors_take_turns);
RUN(host_rounding_comes_back);
TEST_MAIN_END
