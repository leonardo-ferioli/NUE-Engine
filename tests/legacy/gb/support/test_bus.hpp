// The Game Boy around a device in a test: machine::test::TestBus with this console's bus (64 KiB of memory at 0), and a system counter for the devices that are clocked by it. For the modules of the Color too.
//
//   GbTestBus bus;  TestCounter counter(bus);
//   Apu apu(bus, counter, Model::original);
//   bus.advance(kTicksPerFrame);  counter.clear();         a frame, then a write to DIV
#pragma once

#include "machine/support/test_bus.hpp"
#include "nue_legacy/gb/gb.hpp"

namespace nue::legacy::gb::test {

class GbTestBus final : public machine::test::BasicTestBus<gb::Bus> {
public:
    GbTestBus() : BasicTestBus(0x10000) {}
    uint32_t cycle = 8;                                     // 4: double speed. TestCounter::speed changes it as the console does
    uint32_t machine_cycle() const override { return cycle; }
};

class TestCounter final : public SystemCounter {
public:
    explicit TestCounter(GbTestBus& bus) : bus_(bus), zero_(bus.now()) {}
    uint16_t counter() override { return uint16_t((bus_.now() - zero_) / step()); }
    uint64_t falls_at(unsigned bit) override {
        const uint64_t period = (uint64_t(2) << bit) * step();
        return zero_ + ((bus_.now() - zero_) / period + 1) * period;
    }
    void add(CounterListener& listener) override { listeners_.push_back(&listener); }

    void clear() {                                          // a write to DIV
        const uint16_t before = counter();
        zero_ = bus_.now();
        for (CounterListener* l : listeners_) l->counter_cleared(before);
    }
    void speed(uint32_t machine_cycle) {                    // the Color's change of speed, which clears the counter too
        clear();
        bus_.cycle = machine_cycle;
        for (CounterListener* l : listeners_) l->speed_changed();
    }

private:
    uint64_t step() const { return bus_.cycle / 4; }        // ticks of a clock of the processor
    GbTestBus& bus_;
    uint64_t zero_;
    std::vector<CounterListener*> listeners_;
};

}  // namespace nue::legacy::gb::test
