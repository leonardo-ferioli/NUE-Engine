// What the tests of the Game Boy's devices stand on: the bus and the system counter of gb/support/test_bus.hpp.
#include "gb/support/test_bus.hpp"
#include "nue_test.h"

using namespace nue::legacy::gb;
using nue::legacy::gb::test::GbTestBus;
using nue::legacy::gb::test::TestCounter;

namespace {
class Listener final : public CounterListener {
public:
    unsigned cleared = 0, changed = 0;
    uint16_t before = 0;
    void counter_cleared(uint16_t value) override { ++cleared; before = value; }
    void speed_changed() override { ++changed; }
};
}  // namespace

TEST_CASE(the_counter_and_its_bits) {
    GbTestBus bus;
    TestCounter counter(bus);
    Listener listener;
    counter.add(listener);
    CHECK_EQ(counter.falls_at(3), uint64_t(32));                   // 16 clocks of 2 ticks
    bus.advance(31);
    CHECK_EQ(int(counter.counter()), 15);
    CHECK_EQ(counter.falls_at(3), uint64_t(32));
    bus.advance(1);
    CHECK_EQ(counter.falls_at(3), uint64_t(64));
    CHECK_EQ(counter.falls_at(0), uint64_t(36));
    bus.advance(18);
    counter.clear();
    CHECK_EQ(listener.cleared, 1u);
    CHECK_EQ(int(listener.before), 25);
    CHECK_EQ(int(counter.counter()), 0);
    CHECK_EQ(counter.falls_at(3), uint64_t(50 + 32));
    counter.speed(4);
    CHECK_EQ(listener.changed, 1u);
    CHECK_EQ(bus.machine_cycle(), 4u);
    bus.advance(10);
    CHECK_EQ(int(counter.counter()), 10);
}

TEST_MAIN_BEGIN
RUN(the_counter_and_its_bits);
TEST_MAIN_END
