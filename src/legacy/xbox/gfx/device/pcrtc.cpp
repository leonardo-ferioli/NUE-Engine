// PCRTC: the vertical blank's interrupt, the address of the picture that the display reads, and the line it is at.
#include "device/chip.hpp"
#include "device/names.hpp"

namespace nue::legacy::xbox::gfx {
namespace {

constexpr Known kKnown[] = {{0x100}, {0x140}, {0x800, 3}, {0x810}, {0x830, 2}, {0x850}};       // 0x804 configuration (fetch size); 0x810, 0x830, 0x850 cursor and its neighbours

}  // namespace

uint32_t pcrtc_read(Chip& chip, uint32_t offset) {
    if (offset == 0x808) return chip.display.line();
    if (!is_known(kKnown, offset)) chip.unknowns.access(0x600000 + offset, false, 0);
    return chip.pcrtc.get(offset);
}

void pcrtc_write(Chip& chip, uint32_t offset, uint32_t value) {
    switch (offset) {
        case 0x100: chip.pcrtc.drop(0x100, value); return chip.update_line();
        case 0x140: chip.pcrtc.set(0x140, value); return chip.update_line();
        case 0x800: {
            value &= 0x07FFFFFF;
            const bool changed = chip.pcrtc.get(0x800) != value;
            chip.pcrtc.set(0x800, value);
            return chip.display.store_address(changed);
        }
        case 0x808: return;
        default: break;
    }
    if (!is_known(kKnown, offset)) chip.unknowns.access(0x600000 + offset, true, value);
    chip.pcrtc.set(offset, value);
}

}  // namespace nue::legacy::xbox::gfx
