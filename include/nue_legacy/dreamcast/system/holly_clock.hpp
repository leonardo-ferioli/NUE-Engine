// The console's clock, at 0x00710000 beside the sound chip: seconds since the first of January 1950, which a battery keeps going. It shows the time of the console's owner, not that of Greenwich.
//
//   SoundChipClock clock(machine);                                        starts at the host's time
//   SoundChipClock clock(machine, 1577836800);                            starts at a time of its own: the same run each time, also for a program that takes its random numbers from here
//   machine.devices().add(0x00710000, 0xC, clock, "clock");
//
// From there on guest time moves it, so that it agrees with the timers and the pictures the program counts.
#pragma once

#include "nue_legacy/dreamcast/dreamcast.hpp"
#include "nue_legacy/machine/bus.hpp"
#include "nue_legacy/machine/device.hpp"

#include <cstdint>

namespace nue::legacy::dreamcast::system {

class SoundChipClock final : public machine::Device {
public:
    static constexpr uint32_t kFrom1950To1970 = 631152000;         // seconds: what separates its count from that of Unix
    static uint32_t host_time();                                   // the host's local time, counted like this clock counts

    explicit SoundChipClock(machine::Bus& bus) : SoundChipClock(bus, host_time()) {}
    SoundChipClock(machine::Bus& bus, uint32_t seconds);

    uint32_t seconds();                                            // what it shows now
    void set(uint32_t seconds);
    bool locked() const { return !open_; }                         // a program has to open it before it may set it

    uint64_t read(uint32_t address, unsigned bytes) override;
    void write(uint32_t address, uint64_t value, unsigned bytes) override;

private:
    machine::Bus& bus_;
    uint32_t base_;                                                // what it showed at `since_`, a moment of guest time
    uint64_t since_;
    bool open_ = false, told_ = false;
};

}  // namespace nue::legacy::dreamcast::system
