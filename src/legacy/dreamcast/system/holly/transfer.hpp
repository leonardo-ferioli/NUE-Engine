// What the transfers share: the wires that Holly has to the rest of the console, copying between two addresses, and the part of main memory that the program lets them touch.
#pragma once

#include "flow.hpp"
#include "nue_legacy/dreamcast/dreamcast.hpp"
#include "nue_legacy/dreamcast/system/holly.hpp"
#include "nue_legacy/dreamcast/system/parts.hpp"
#include "nue_legacy/machine/bus.hpp"
#include "registers.hpp"

#include <algorithm>
#include <cstdint>

namespace nue::legacy::dreamcast::system::holly {

// Lines of SB_ISTERR that dreamcast.hpp has no name for.
enum ErrorLine : unsigned {
    kErrorPvrAddress = 64 + 6, kErrorPvrOverrun = 64 + 7, kErrorMapleOverrun = 64 + 9, kErrorG1Overrun = 64 + 13,
    kErrorG2Overrun = 64 + 19,                                     // of the first channel; the others follow, as they do after kErrorG2
    kErrorSortCommand = 64 + 28,
};

struct Wiring {
    Wiring(machine::Bus& to, const HollySettings& with) : bus(to), settings(with) { settings.piece = std::max(settings.piece & ~31u, 32u); }

    machine::Bus& bus;
    HollySettings settings;                                        // nobody changes them afterwards
    Registers registers;
    DmaChannel2* channel2 = nullptr;
    MapleBus* maple = nullptr;
    GdData* gd = nullptr;
};

constexpr bool in_main_memory(uint32_t address) { return (address & 0x1C000000u) == 0x0C000000u; }

// The bytes from `from` to `to`, both physical, as they lie in memory. Neither end needs to be memory. A `port` takes them all at the one address `to`.
void carry(machine::Bus& bus, uint32_t from, uint32_t to, uint32_t bytes, bool port = false);

// One of the four windows (SB_MDAPRO, SB_GDAPRO, SB_G2APRO, SB_PDAPRO): how many bytes a transfer may touch from `address` on. 0: not even the first.
uint32_t room(uint32_t window, uint32_t address);

}  // namespace nue::legacy::dreamcast::system::holly
