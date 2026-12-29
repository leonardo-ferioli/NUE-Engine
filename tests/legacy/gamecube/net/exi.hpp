// The console's side of the expansion interface, as a driver uses it: a register is named, bytes go one way, the device is let go.
#pragma once
#include "nue_legacy/dol/system/expansion.hpp"

#include <cstdint>
#include <vector>

namespace exi {
using namespace nue::legacy;
using Bytes = std::vector<uint8_t>;

class Driver {
public:
    explicit Driver(dol::ExiDevice& device) : device_(device) {}

    // Registers of the adapter: two bytes name one.
    uint32_t adapter(uint32_t reg, uint32_t bytes = 1) {
        begin({uint8_t(reg), 0});
        return end(bytes);
    }
    void adapter_write(uint32_t reg, uint32_t value, uint32_t bytes = 1) {
        begin({uint8_t(0x40 | reg), 0});
        finish(value, bytes);
    }
    // Registers and memory of the chip: four bytes. Values of several bytes have the lowest first.
    uint32_t chip(uint32_t address, uint32_t bytes = 1) {
        const Bytes b = read(address, bytes);
        uint32_t v = 0;
        for (uint32_t i = bytes; i-- > 0;) v = v << 8 | b[i];
        return v;
    }
    void chip_write(uint32_t address, uint32_t value, uint32_t bytes = 1) {
        Bytes b;
        for (uint32_t i = 0; i < bytes; ++i) b.push_back(uint8_t(value >> 8 * i));
        write(address, b);
    }
    Bytes read(uint32_t address, uint32_t bytes) {           // DMA
        begin({0x80, uint8_t(address >> 8), uint8_t(address), 0});
        Bytes b(bytes);
        device_.read(b);
        device_.deselect();
        return b;
    }
    void write(uint32_t address, const Bytes& bytes) {
        begin({0xC0, uint8_t(address >> 8), uint8_t(address), 0});
        device_.write(bytes);
        device_.deselect();
    }

private:
    void begin(const Bytes& header) {
        device_.select();
        for (const uint8_t b : header) device_.exchange(b);
    }
    uint32_t end(uint32_t bytes) {
        uint32_t v = 0;
        for (uint32_t i = 0; i < bytes; ++i) v = v << 8 | device_.exchange(0);
        device_.deselect();
        return v;
    }
    void finish(uint32_t value, uint32_t bytes) {
        for (uint32_t i = bytes; i-- > 0;) device_.exchange(uint8_t(value >> 8 * i));
        device_.deselect();
    }
    dol::ExiDevice& device_;
};

}  // namespace exi
