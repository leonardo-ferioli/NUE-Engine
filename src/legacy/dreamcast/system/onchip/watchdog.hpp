// The watchdog: a counter of 8 bits that goes up. As an interval timer it asks for an interrupt each time it is through; as a watchdog it resets the console, unless the program has written it back in time.
#pragma once

#include "nue_legacy/machine/clock.hpp"
#include "part.hpp"

namespace nue::legacy::dreamcast::system::onchip {

class Watchdog final : public Block {
public:
    explicit Watchdog(Wiring& wiring) : Block(wiring), over_([this](uint64_t) { follow(); }) {}
    ~Watchdog() override { clock().cancel(over_); }
    uint32_t look(uint32_t address, bool taken) override;
    void write(uint32_t address, uint32_t value) override;
    void reset() override;

private:
    uint64_t period() const { return uint64_t(32) << (registers()[kWtcsr] & 7); }                       // processor cycles for each count
    void begin() { since_ = wiring_.now() / period(); }
    void count();
    void announce();
    void follow() { count(); announce(); }

    machine::Event over_;
    uint64_t since_ = 0;                                           // when the value in WTCNT was right, in counts
};

}  // namespace nue::legacy::dreamcast::system::onchip
