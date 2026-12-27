// What a hardware module may ask of the machine it is in. A module that only knows this interface builds and is tested without the bridge: its test passes a TestBus
// (tests/legacy/machine/support/test_bus.hpp), a program passes the console's machine.
#pragma once

#include "nue_legacy/machine/clock.hpp"

#include <cstdint>
#include <cstring>

namespace nue::legacy::machine {

class Bus {
public:
    virtual ~Bus() = default;
    // Interrupt lines, by the console's own numbers (saturn::Line, dreamcast::Line, gb::Irq). `raise` is an edge; `lower` ends a line that stays up until the device is served.
    virtual void raise(unsigned line) = 0;
    virtual void lower(unsigned line) { (void)line; }
    // Guest time, in the console's unit.
    virtual Clock& clock() = 0;
    uint64_t now() { return clock().now(); }

    // An access as the processor makes it, to memory or to a device, for whoever moves data by itself (DMA). `address` is the physical one. No time passes.
    virtual uint64_t read(uint32_t address, unsigned bytes) = 0;
    virtual void write(uint32_t address, uint64_t value, unsigned bytes) = 0;
    // Guest memory at a physical address, for a transfer that wants the bytes themselves: null when any byte of the range is not plain memory.
    virtual uint8_t* memory(uint32_t address, uint32_t bytes) { (void)address; (void)bytes; return nullptr; }
    // A whole transfer: `count` bytes as they lie in guest memory, to or from memory or one device, which may take them at once (Device::write_block). This is how a DMA controller reaches a device that it does not
    // know: the tile accelerator, sound memory, video memory. The machines with DMA answer it with their map; by default it is one byte after the other. No time passes.
    virtual void write_block(uint32_t address, const uint8_t* bytes, uint32_t count) {
        if (uint8_t* to = memory(address, count)) std::memcpy(to, bytes, count);
        else for (uint32_t i = 0; i < count; ++i) write(address + i, bytes[i], 1);
    }
    virtual void read_block(uint32_t address, uint8_t* bytes, uint32_t count) {
        if (const uint8_t* from = memory(address, count)) std::memcpy(bytes, from, count);
        else for (uint32_t i = 0; i < count; ++i) bytes[i] = uint8_t(read(address + i, 1));
    }
    // The guest may be about to run code that was just written or loaded there (a transfer ended): recompiled code for the old bytes must not be used any more.
    virtual void wrote_code(uint32_t address, uint32_t bytes) { (void)address; (void)bytes; }
};

}  // namespace nue::legacy::machine
