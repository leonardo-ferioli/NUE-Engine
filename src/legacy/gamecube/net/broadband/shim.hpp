// The adapter's own registers: between the console and the Ethernet chip sits another one, which says who it is, asks the driver to prove that it is Nintendo's, and
// gathers the interrupts. Nobody has documented it; what is here is what the driver of libogc does with it, seen from the other side.
#pragma once
#include "nue_legacy/dol/bridge/bus.hpp"
#include "seen.hpp"

#include <functional>

namespace nue::legacy::gamecube::bba {

class Shim {
public:
    Shim(dol::Clock& clock, std::function<void()> changed);
    ~Shim();
    Shim(const Shim&) = delete;
    Shim& operator=(const Shim&) = delete;

    // `index`: which byte since the register was named, the most significant first.
    uint8_t read(uint32_t reg, uint32_t index, bool chip);
    void write(uint32_t reg, uint32_t index, uint8_t value);
    bool line(bool chip) const { return status(chip) & mask_; }
private:
    enum : uint8_t { kFinished = 0x08, kAsked = 0x10, kChip = 0x80 };
    uint8_t status(bool chip) const { return uint8_t(status_ | (chip ? kChip : 0)); }
    void reset();
    void start(uint8_t value);
    void answered();

    dol::Clock& clock_;
    std::function<void()> changed_;
    Seen seen_;
    uint8_t mask_ = 0, status_ = 0, start_ = 0, result_ = 0;
    uint16_t device_ = 0xD107;
    uint32_t challenge_ = 0, answer_ = 0;
    uint32_t mixed_ = 0;                                     // where the next challenge comes from
    bool proved_ = false;                                    // asked since the last reset
    dol::Clock::Event asking_ = 0;
};

}  // namespace nue::legacy::gamecube::bba
