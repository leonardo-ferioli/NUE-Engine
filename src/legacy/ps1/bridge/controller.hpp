// The registers that belong to the machine itself and to no device: the interrupt controller, the timing and size of the bus' regions, the cache control register, and the second expansion port, which is empty.
#pragma once

#include "nue_legacy/ps1/bridge/machine.hpp"

namespace nue::legacy::ps1 {

inline constexpr uint32_t kIrqLines = 0x7FF;                                 // the bits that I_STAT and I_MASK have
inline constexpr uint32_t kCacheControl = 0xFFFE0130;

struct Machine::Controller final : mips::Device {
    explicit Controller(Machine& m) : machine(m) {}
    void add_to(mips::DeviceMap& map);
    uint64_t read(uint32_t address, unsigned bytes) override;
    void write(uint32_t address, uint64_t value, unsigned bytes) override;

    // The registers that only keep what is written: the one at this address, or null.
    uint32_t* kept(uint32_t address);

    Machine& machine;
    // As the console's kernel leaves them (psx-spx, "Memory Control"): base of expansion ports 1 and 2; delay and size of port 1, port 3, ROM, sound chip, disc drive, port 2; the common delays.
    uint32_t bus[9] = {0x1F000000, 0x1F802000, 0x0013243F, 0x00003022, 0x0013243F, 0x200931E1, 0x00020843, 0x00070777, 0x00031125};
    uint32_t ram_size = 0x00000B88;                                          // 8 MiB of addresses for 2 MiB of memory
    uint32_t cache = 0x0001E988;                                             // instruction cache and scratchpad on
};

}  // namespace nue::legacy::ps1
