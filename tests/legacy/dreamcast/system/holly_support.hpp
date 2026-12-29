// What the tests of Holly share: the console around it. Its lines come back to it, as they do through the interrupt controller of a real one; whatever a transfer reaches writes down what it gets; and memory has
// contents that say where they are from. Rates are chosen by the tests, so that a byte takes a whole number of cycles and the expected times can be counted by hand.
#pragma once

#include "machine/support/test_bus.hpp"
#include "nue/core.h"
#include "nue_legacy/dreamcast/dreamcast.hpp"
#include "nue_legacy/dreamcast/system/holly.hpp"
#include "nue_test.h"

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <string>
#include <utility>
#include <vector>

namespace nue::legacy::dreamcast::test {

using machine::test::TestBus;

inline constexpr uint32_t kMemory = 0x0C000000;                    // main memory, by its physical address

// The byte that lies `i` bytes behind the start of memory or of a device. No two of the 256 pages of 256 bytes in 64 KiB are the same.
inline uint8_t pattern(uint32_t i) { return uint8_t(i * 7 + (i >> 8) * 31 + (i >> 16) * 101 + 5); }

// 16 MiB of memory that repeat up to 0x0FFFFFFF, as in the console, and lines that go on to `part`.
class HollyBus final : public TestBus {
public:
    HollyBus() : TestBus(kRamBytes, kMemory) {}
    system::InterruptPart* part = nullptr;

    void raise(unsigned line) override {
        TestBus::raise(line);
        if (part) part->raise(line);
    }
    void lower(unsigned line) override {
        TestBus::lower(line);
        if (part) part->lower(line);
    }
    uint8_t* memory(uint32_t address, uint32_t bytes) override { return TestBus::memory(folded(address), bytes); }
    void read_block(uint32_t address, uint8_t* bytes, uint32_t count) override {
        while (!memory(address, count) && memory(address, 1)) {
            const uint32_t part_of_it = std::min(count, kRamBytes - (address & (kRamBytes - 1)));
            TestBus::read_block(address, bytes, part_of_it);
            address += part_of_it;
            bytes += part_of_it;
            count -= part_of_it;
        }
        TestBus::read_block(address, bytes, count);
    }
    void write_block(uint32_t address, const uint8_t* bytes, uint32_t count) override {
        while (!memory(address, count) && memory(address, 1)) {
            const uint32_t part_of_it = std::min(count, kRamBytes - (address & (kRamBytes - 1)));
            TestBus::write_block(address, bytes, part_of_it);
            address += part_of_it;
            bytes += part_of_it;
            count -= part_of_it;
        }
        TestBus::write_block(address, bytes, count);
    }

private:
    static uint32_t folded(uint32_t address) { return (address & 0x1C000000u) == kMemory ? kMemory | (address & (kRamBytes - 1)) : address; }
};

// At the other end of a transfer: writes down each block with its address and its moment, and gives pattern(address).
class Recorder final : public machine::Device {
public:
    struct Block {
        uint32_t address;
        uint64_t when;
        std::vector<uint8_t> bytes;
    };
    explicit Recorder(machine::Bus& bus) : bus_(bus) {}
    std::vector<Block> blocks;

    std::vector<uint8_t> all() const {
        std::vector<uint8_t> together;
        for (const Block& b : blocks) together.insert(together.end(), b.bytes.begin(), b.bytes.end());
        return together;
    }
    // Every block went to `address`, or each one behind the one before.
    bool at_one_address(uint32_t address) const {
        return !blocks.empty() && std::all_of(blocks.begin(), blocks.end(), [address](const Block& b) { return b.address == address; });
    }
    bool in_a_row(uint32_t address) const {
        for (const Block& b : blocks) {
            if (b.address != address) return false;
            address += uint32_t(b.bytes.size());
        }
        return !blocks.empty();
    }

    uint64_t read(uint32_t address, unsigned bytes) override {
        uint64_t v = 0;
        for (unsigned i = 0; i < bytes; ++i) v |= uint64_t(pattern(address + i)) << 8 * i;
        return v;
    }
    void write(uint32_t address, uint64_t value, unsigned bytes) override {
        Block b{address, bus_.now(), {}};
        for (unsigned i = 0; i < bytes; ++i) b.bytes.push_back(uint8_t(value >> 8 * i));
        blocks.push_back(std::move(b));
    }
    void write_block(uint32_t address, const uint8_t* bytes, uint32_t count, bool) override { blocks.push_back({address, bus_.now(), std::vector<uint8_t>(bytes, bytes + count)}); }
    void read_block(uint32_t address, uint8_t* bytes, uint32_t count, bool) override {
        for (uint32_t i = 0; i < count; ++i) bytes[i] = pattern(address + i);
    }

private:
    machine::Bus& bus_;
};

// Channel 2 of the DMA controller on the processor's chip.
class ChipChannel2 final : public system::DmaChannel2 {
public:
    bool switched_on = true;
    uint32_t from = kMemory;
    std::vector<uint32_t> ended;                                   // bytes of each transfer that is over

    bool open() const override { return switched_on; }
    uint32_t source() const override { return from; }
    void finished(uint32_t bytes) override {
        ended.push_back(bytes);
        from += bytes;
    }
};

// A processor cycle for each byte: 200 million of both a second.
inline system::HollySettings one_cycle_a_byte(uint32_t piece = 0x4000) {
    system::HollySettings s;
    s.piece = piece;
    s.rates.channel2 = s.rates.sort = s.rates.power_vr = s.rates.disc = s.rates.sound = s.rates.expansion = uint32_t(kClock);
    return s;
}

struct Rig {
    explicit Rig(const system::HollySettings& settings = one_cycle_a_byte()) : holly(bus, settings) { bus.part = &holly; }
    HollyBus bus;
    system::Holly holly;

    // Registers by the low half of their address.
    uint32_t get(uint32_t low) { return uint32_t(holly.read(0x005F0000u | low, 4)); }
    void set(uint32_t low, uint32_t value) { holly.write(0x005F0000u | low, value, 4); }

    // Memory by its physical address.
    void fill(uint32_t address, uint32_t count) {
        for (uint32_t i = 0; i < count; ++i) *bus.memory(address + i, 1) = pattern(address - kMemory + i);
    }
    std::vector<uint8_t> memory(uint32_t address, uint32_t count) {
        std::vector<uint8_t> bytes(count);
        bus.read_block(address, bytes.data(), count);
        return bytes;
    }
    uint32_t word(uint32_t address) { return uint32_t(bus.read(address, 4)); }
    void put(uint32_t address, const std::vector<uint32_t>& words) {
        for (uint32_t v : words) {
            bus.write(address, v, 4);
            address += 4;
        }
    }
    unsigned count(unsigned line) const { return bus.count(line); }
    // The cycles until `line` comes, and time goes up to there; `most` + 1 when it does not come.
    uint64_t until(unsigned line, uint64_t most) {
        const unsigned before = count(line);
        const uint64_t begin = bus.now();
        while (count(line) == before && bus.clock().next() <= begin + most) bus.clock().skip();
        return count(line) == before ? most + 1 : bus.now() - begin;
    }
};

// `count` bytes as a Recorder gives them from `address` on.
inline std::vector<uint8_t> given_from(uint32_t address, uint32_t count) {
    std::vector<uint8_t> bytes(count);
    for (uint32_t i = 0; i < count; ++i) bytes[i] = pattern(address + i);
    return bytes;
}

// The lines that Holly writes to the log while this lives.
class LogOfHolly {
public:
    LogOfHolly() {
        nue_log_sink_desc d;
        NUE_STRUCT_INIT(&d);
        d.kind = NUE_LOG_SINK_CALLBACK;
        d.min_level = NUE_LOG_INFO;
        d.callback = &LogOfHolly::line;
        d.userdata = this;
        nue_log_add_sink(&d, &id_);
    }
    ~LogOfHolly() { nue_log_remove_sink(id_); }
    LogOfHolly(const LogOfHolly&) = delete;
    LogOfHolly& operator=(const LogOfHolly&) = delete;

    std::vector<std::string> lines;
    unsigned with(const char* text) const {
        unsigned n = 0;
        for (const std::string& line : lines) n += line.find(text) != std::string::npos;
        return n;
    }

private:
    static void NUE_CALL line(void* self, const nue_log_record* r) { if (std::strcmp(r->tag, "dreamcast.system") == 0) static_cast<LogOfHolly*>(self)->lines.emplace_back(r->message); }
    nue_log_sink_id id_ = 0;
};

}  // namespace nue::legacy::dreamcast::test
