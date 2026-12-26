// The expansion interface (EXI): three channels with up to three devices each, that exchange bytes with the processor. Memory cards, the clock and settings of the
// console, the font in the boot ROM, the Broadband Adapter.
#pragma once
#include "nue_legacy/dol/bridge/bus.hpp"

#include <memory>
#include <span>

namespace nue::legacy::dol {

class ExiDevice {
public:
    virtual ~ExiDevice() = default;
    virtual void select() {}                                  // the chip select line goes low: a new command
    virtual void deselect() {}
    virtual uint8_t exchange(uint8_t out) = 0;                // one byte each way
    virtual void read(std::span<uint8_t> to) { for (uint8_t& b : to) b = exchange(0); }              // DMA; overridden where it matters for speed
    virtual void write(std::span<const uint8_t> from) { for (const uint8_t b : from) exchange(b); }
    virtual bool interrupt() const { return false; }
    virtual bool present() const { return true; }
};

// The registers at 0x0C006800 (0x0D006800 on the Wii).
class ExpansionInterface : public Device {
public:
    static std::unique_ptr<ExpansionInterface> create(Machine machine);
    static constexpr uint32_t kBytes = 0x40;
    virtual void insert(uint32_t channel, uint32_t slot, ExiDevice* device) = 0;      // null takes it out; raises the insertion interrupt. The device outlives it
    virtual void update(uint32_t channel) = 0;                                        // the device's interrupt() may have changed
};

}  // namespace nue::legacy::dol
