// Sound memory for the tests: bytes that wrap, a record of every access in order, and blocks that are easy to recognise when they are heard.
#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

#include "nue_legacy/spu/voice.hpp"

namespace spu_test {

struct Access {
    char kind;                                         // 'b': a block, 'r': a halfword read, 'w': one written
    uint32_t address;
    bool operator==(const Access& other) const { return kind == other.kind && address == other.address; }
};

class Memory : public nue::legacy::spu::SoundMemory {
public:
    explicit Memory(size_t size) : bytes(size) {}

    void read_block(uint32_t address, uint8_t block[16]) override {
        log.push_back({'b', address});
        for (uint32_t i = 0; i < 16; ++i) block[i] = bytes[(address + i) % bytes.size()];
    }
    int16_t read(uint32_t address) override {
        log.push_back({'r', address});
        return peek(address);
    }
    void write(uint32_t address, int16_t value) override {
        log.push_back({'w', address});
        poke(address, value);
    }

    int16_t peek(uint32_t address) const { return int16_t(uint16_t(bytes[address % bytes.size()] | (bytes[(address + 1) % bytes.size()] << 8))); }
    void poke(uint32_t address, int16_t value) {
        bytes[address % bytes.size()] = uint8_t(uint16_t(value) & 255);
        bytes[(address + 1) % bytes.size()] = uint8_t(uint16_t(value) >> 8);
    }
    // A block of 28 samples of `value` * 0x1000 (-8 to 7): shift 0, filter 0.
    void flat(uint32_t address, uint8_t flags, int value) {
        bytes[address] = 0;
        bytes[address + 1] = flags;
        for (uint32_t i = 2; i < 16; ++i) bytes[address + i] = uint8_t((value & 15) * 0x11);
    }
    void put(uint32_t address, const std::vector<uint8_t>& data) {
        for (size_t i = 0; i < data.size(); ++i) bytes[address + i] = data[i];
    }

    std::vector<uint8_t> bytes;
    std::vector<Access> log;
};

// An envelope that is at 0x7FF7 a few samples after the key on and stays there: attack in three steps, one step of the slowest decay (sample 16 at the latest), a sustain that never steps.
constexpr uint16_t kHoldAdsr1 = 0x00FF, kHoldAdsr2 = 0x1FC0;

}  // namespace spu_test
