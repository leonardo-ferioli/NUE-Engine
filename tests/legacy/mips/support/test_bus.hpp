// The machine around a device in a test: memory, a clock, and a record of the interrupts it raised. A hardware module that is tested with this needs no bridge.
#pragma once

#include "nue_legacy/mips/bus.hpp"

#include <vector>

namespace nue::legacy::mips::test {

class TestBus final : public Bus {
public:
    explicit TestBus(uint32_t memory_bytes = 0x200000) : memory_(memory_bytes) {}

    std::vector<unsigned> raised;                          // in the order they came
    uint32_t lines = 0;                                    // raised and not lowered
    std::vector<uint8_t>& bytes() { return memory_; }
    unsigned count(unsigned line) const { unsigned n = 0; for (unsigned l : raised) n += l == line; return n; }
    // Lets guest time pass: every event on the way runs at its own time.
    void advance(uint64_t cycles) {
        const uint64_t end = clock_.now() + cycles;
        while (clock_.next() <= end) clock_.skip();
        if (clock_.now() < end) clock_.spend(end - clock_.now());
    }

    void raise(unsigned line) override { raised.push_back(line); lines |= 1u << line; }
    void lower(unsigned line) override { lines &= ~(1u << line); }
    Clock& clock() override { return clock_; }
    uint8_t* memory(uint32_t physical, uint32_t bytes) override { return uint64_t(physical) + bytes <= memory_.size() ? memory_.data() + physical : nullptr; }

private:
    Clock clock_;
    std::vector<uint8_t> memory_;
};

}  // namespace nue::legacy::mips::test
