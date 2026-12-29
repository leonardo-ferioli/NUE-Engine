// What every part of the chip has: the way to the machine, and the questions that onchip.cpp asks it.
#pragma once

#include "nue_legacy/dreamcast/dreamcast.hpp"
#include "nue_legacy/dreamcast/system/onchip.hpp"
#include "nue_legacy/machine/bus.hpp"
#include "registers.hpp"

#include <bitset>
#include <cstdint>
#include <functional>

namespace nue::legacy::dreamcast::system::onchip {

inline constexpr uint64_t kPeripheral = 4;                         // processor cycles in one of the clock that the devices on the chip count by: 200 and 50 MHz
inline constexpr uint64_t kBus = 2;                                // and in one of the bus to memory, 100 MHz

// Lines that dreamcast.hpp has no name for. The first is one line for all channels, up while DMAOR says that an address was wrong; the second is up while a byte was lost.
enum ChipLine : unsigned { kFirstLine = 96, kDmaError = 108, kSerialBreak = 109, kLinesEnd = 128 };

struct Wiring {
    Wiring(machine::Bus& to, const OnChipSettings& with) : bus(to), settings(with), registers(with.report_limit) {}

    machine::Bus& bus;
    OnChipSettings settings;
    Registers registers;
    std::function<void(uint32_t)> cache_control;
    std::function<void(unsigned, uint32_t)> queue_target;
    std::function<void(bool)> watchdog_reset;

    uint64_t now() const { return bus.now(); }
    // A line as its flag says: the bus hears of it only when it changes.
    void line(unsigned number, bool up) {
        if (up_[number - kFirstLine] == up) return;
        up_[number - kFirstLine] = up;
        if (up) bus.raise(number); else bus.lower(number);
    }

private:
    std::bitset<kLinesEnd - kFirstLine> up_;
};

// A part answers for the registers that are `action` in the table. Everything else is kept by the table alone.
class Block {
public:
    explicit Block(Wiring& wiring) : wiring_(wiring) {}
    virtual ~Block() = default;
    Block(const Block&) = delete;
    Block& operator=(const Block&) = delete;

    // What the program reads there. A read that changes something is told as such; without that (a write of half a register) it is only looked at.
    virtual uint32_t look(uint32_t address, bool taken) { (void)taken; return registers()[address]; }
    virtual void write(uint32_t address, uint32_t value) = 0;      // all of the register, cut to the bits that can be changed
    virtual void reset() {}                                        // the table has the values of the start already

protected:
    Registers& registers() { return wiring_.registers; }
    const Registers& registers() const { return wiring_.registers; }
    machine::Clock& clock() { return wiring_.bus.clock(); }

    Wiring& wiring_;
};

}  // namespace nue::legacy::dreamcast::system::onchip
