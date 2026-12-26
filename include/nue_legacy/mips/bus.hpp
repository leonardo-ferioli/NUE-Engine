// What a hardware module may ask of the machine it is in. A module that only knows this interface builds and is tested without the bridge: its test passes a TestBus
// (tests/legacy/mips/support/test_bus.hpp), a program passes the console's machine.
#pragma once

#include "nue_legacy/mips/clock.hpp"

namespace nue::legacy::mips {

class Bus {
public:
    virtual ~Bus() = default;
    // Interrupt lines, by the console's own numbers (ps1::Irq, ps2::Intc, ps2::IopIrq, n64::Mi). `raise` is an edge; `lower` ends a line that stays up until the device is served.
    virtual void raise(unsigned line) = 0;
    virtual void lower(unsigned line) { (void)line; }
    // Guest time, in cycles of the processor whose bus this is.
    virtual Clock& clock() = 0;
    // Guest memory at a physical address, for a transfer: null when any byte of the range is not memory.
    virtual uint8_t* memory(uint32_t physical, uint32_t bytes) = 0;
    // The guest is about to run code that was just written or loaded there (a transfer ended): recompiled code for the old bytes must not be used any more.
    virtual void wrote_code(uint32_t physical, uint32_t bytes) { (void)physical; (void)bytes; }
};

}  // namespace nue::legacy::mips
