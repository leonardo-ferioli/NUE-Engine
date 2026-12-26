// The units behind the registers of the system module: timers, DMA, the queue between the processors, the divider, the card, the serial bus, the clock. io/ has the table that
// sends an access to its unit and owns IE, IF and IME.
#pragma once
#include "nue_legacy/nds/bridge/machine.hpp"

namespace nue::legacy::nds {

enum class DmaStart : uint32_t { Now, VBlank, HBlank, DisplayLine, MemoryDisplay, Slot1, Slot2, Geometry, Wireless };

// What a unit asks of the others.
class Board {
public:
    virtual ~Board() = default;
    virtual Machine& machine() = 0;
    virtual void raise(Processor p, uint32_t interrupts) = 0;                               // bits of IF
    virtual void start_dma(Processor p, DmaStart why) = 0;                                  // the channels that wait for this
    virtual Processor slot1_owner() const = 0;                                              // EXMEMCNT
};
class Unit {
public:
    virtual ~Unit() = default;
    virtual void reset() = 0;
    // `address` is aligned to `bytes` (1, 2, 4). Only addresses that the unit was given in io/map.cpp arrive here.
    virtual uint32_t read(Processor p, uint32_t address, uint32_t bytes, Cycle now) = 0;
    virtual void write(Processor p, uint32_t address, uint32_t value, uint32_t bytes, Cycle now) = 0;
    virtual Cycle next(Cycle now) { (void)now; return kNever; }                             // when something of it happens by itself
    virtual void run(Cycle now) { (void)now; }
};

}  // namespace nue::legacy::nds
