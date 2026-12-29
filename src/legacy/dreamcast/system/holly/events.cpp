#include "events.hpp"

#include "nue/core.h"

#include <bit>

namespace nue::legacy::dreamcast::system::holly {

namespace {

const char* error_name(unsigned bit) {
    if (bit >= 15 && bit <= 18) return "a transfer of the G2 bus has an address that it may not touch";
    if (bit >= 19 && bit <= 22) return "a transfer of the G2 bus ran out of the memory that it may touch";
    switch (bit) {
        case 0: return "the PowerVR2's cache for depths is full";
        case 1: return "the PowerVR2 was too late for the picture";
        case 2: return "the parameters of the tile accelerator do not fit in their memory";
        case 3: return "the object lists of the tile accelerator do not fit in their memory";
        case 4: return "the tile accelerator got a parameter that does not exist";
        case 5: return "the queue of the tile accelerator is full";
        case 6: return "a transfer of the PowerVR2 has an address that it may not touch";
        case 7: return "a transfer of the PowerVR2 ran out of the memory that it may touch";
        case 8: return "a transfer for the controllers has an address that it may not touch";
        case 9: return "an answer of a controller ran out of the memory that it may touch";
        case 11: return "a list for the controllers has a command that does not exist";
        case 12: return "a transfer from the disc has an address that it may not touch";
        case 13: return "a transfer from the disc ran out of the memory that it may touch";
        case 28: return "a list of sorted polygons leads out of memory";
        default: return "no name for it";
    }
}

}  // namespace

void Events::raise(unsigned line) {
    Registers& r = wiring_.registers;
    const uint32_t bit = 1u << (line & 31);
    if (line < 32) {
        r[kIstNrm] |= bit & r.find(kIstNrm)->bits;
    } else if (line < 64) {
        r[kIstExt] |= bit & r.find(kIstExt)->bits;
    } else if (line < 96) {
        r[kIstErr] |= bit & r.find(kIstErr)->bits;
        if (told_ & bit) return;
        told_ |= bit;
        nue_log_write(NUE_LOG_WARN, "dreamcast.system", nullptr, 0, "error %u in SB_ISTERR: %s", line & 31, error_name(line & 31));
    }
}

// Only the devices outside of Holly take back what they said: the others have a moment and no state.
void Events::lower(unsigned line) {
    if (line >= 32 && line < 64) wiring_.registers[kIstExt] &= ~(1u << (line & 31));
}

uint32_t Events::happened() const {
    const Registers& r = wiring_.registers;
    return r[kIstNrm] | (r[kIstExt] ? 1u << 30 : 0u) | (r[kIstErr] ? 1u << 31 : 0u);
}

void Events::acknowledge(uint32_t address, uint32_t bits) {
    if (address == kIstExt) {
        if (bits) wiring_.registers.refused(address, 0, "an external interrupt ends at its device");
        return;
    }
    wiring_.registers[address] &= ~bits;                           // bits 30 and 31 of SB_ISTNRM are not in the register: they follow the other two
}

sh::Interrupt Events::pending() const {
    const Registers& r = wiring_.registers;
    static constexpr struct { uint32_t masks; unsigned level; uint32_t code; } kLevels[] = {{kIml6Nrm, 6, 0x320}, {kIml4Nrm, 4, 0x360}, {kIml2Nrm, 2, 0x3A0}};
    for (const auto& level : kLevels)
        for (unsigned kind = 0; kind < 3; ++kind)
            if (const uint32_t waiting = r[kIstNrm + 4 * kind] & r[level.masks + 4 * kind]) return {level.level, level.code, 32 * kind + unsigned(std::countr_zero(waiting))};
    return {};
}

}  // namespace nue::legacy::dreamcast::system::holly
