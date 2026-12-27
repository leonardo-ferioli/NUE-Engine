// The machine around a device in a test: memory, other devices, a clock, and a record of the interrupts it raised. A hardware module that is tested with this needs no bridge and no processor.
//
//   TestBus bus;                                            16 MiB of memory at address 0; TestBus(bytes, begin, big_endian) for another
//   Timer timer(bus);
//   bus.devices.add(0xFF04, 4, timer, "timer");             only when the test or another device goes through the bus
//   timer.write(0xFF07, 5, 1);  bus.advance(1000);  CHECK_EQ(bus.count(kIrqTimer), 1u);
//
// A console whose bus says more than machine::Bus has one of its own over the same class: saturn/support/test_bus.hpp, gb/support/test_bus.hpp.
#pragma once

#include "nue_legacy/machine/bus.hpp"
#include "nue_legacy/machine/device.hpp"
#include "nue_legacy/machine/endian.hpp"

#include <set>
#include <utility>
#include <vector>

namespace nue::legacy::machine::test {

template <class Base> class BasicTestBus : public Base {
public:
    explicit BasicTestBus(uint32_t memory_bytes = 0x1000000, uint32_t memory_begin = 0, bool big_endian = false) : begin_(memory_begin), big_(big_endian), memory_(memory_bytes) {}

    std::vector<unsigned> raised;                          // in the order they came
    std::set<unsigned> lines;                              // raised and not lowered
    std::vector<std::pair<uint32_t, uint32_t>> code_writes;
    DeviceMap devices;                                     // before memory

    std::vector<uint8_t>& bytes() { return memory_; }
    unsigned count(unsigned line) const { unsigned n = 0; for (unsigned l : raised) n += l == line; return n; }
    // Lets guest time pass: every event on the way runs at its own time.
    void advance(uint64_t ticks) {
        const uint64_t end = clock_.now() + ticks;
        while (clock_.next() <= end) clock_.skip();
        if (clock_.now() < end) clock_.spend(end - clock_.now());
    }

    void raise(unsigned line) override { raised.push_back(line); lines.insert(line); }
    void lower(unsigned line) override { lines.erase(line); }
    Clock& clock() override { return clock_; }
    uint64_t read(uint32_t address, unsigned bytes) override {
        if (devices.find(address)) return devices.read(address, bytes);
        uint64_t v = 0;
        if (const uint8_t* p = memory(address, bytes)) for (unsigned i = 0; i < bytes; ++i) v |= uint64_t(p[i]) << 8 * (big_ ? bytes - 1 - i : i);
        return v;
    }
    void write(uint32_t address, uint64_t value, unsigned bytes) override {
        if (devices.find(address)) return devices.write(address, value, bytes);
        if (uint8_t* p = memory(address, bytes)) for (unsigned i = 0; i < bytes; ++i) p[i] = uint8_t(value >> 8 * (big_ ? bytes - 1 - i : i));
    }
    uint8_t* memory(uint32_t address, uint32_t bytes) override {
        const uint32_t at = address - begin_;
        return uint64_t(at) + bytes <= memory_.size() ? memory_.data() + at : nullptr;
    }
    void write_block(uint32_t address, const uint8_t* bytes, uint32_t count) override {
        if (devices.find(address)) devices.write_block(address, bytes, count, big_);
        else if (uint8_t* p = memory(address, count)) std::memcpy(p, bytes, count);
    }
    void read_block(uint32_t address, uint8_t* bytes, uint32_t count) override {
        if (devices.find(address)) devices.read_block(address, bytes, count, big_);
        else if (const uint8_t* p = memory(address, count)) std::memcpy(bytes, p, count);
    }
    void wrote_code(uint32_t address, uint32_t bytes) override { code_writes.emplace_back(address, bytes); }

private:
    Clock clock_;
    uint32_t begin_;
    bool big_;
    std::vector<uint8_t> memory_;
};
using TestBus = BasicTestBus<Bus>;

}  // namespace nue::legacy::machine::test
