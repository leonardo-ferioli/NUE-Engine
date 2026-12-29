// PGRAPH's registers: the graphics engine as the game's interrupt routines see it. The state of the 3D class is not here but in the front end; the few registers that show
// a part of it are written when the method comes.
#include "device/chip.hpp"
#include "device/names.hpp"

namespace nue::legacy::xbox::gfx {
namespace {

// Remembered only: 0x080 debug words, 0x160 cached contexts, 0x710 surface and its neighbours, 0x764 FIFO interface, 0x780 table of contexts, 0x800 limits, 0x880 debug, 0x900
// the tiled regions as PFB has them, 0xB00 pattern and beta of the 2D classes.
constexpr Known kKnown[] = {{0x080, 8}, {0x100}, {0x108}, {0x140, 8}, {0x160, 40}, {0x700, 5}, {0x71C, 2}, {0x750, 2}, {0x760, 4}, {0x780, 2}, {0x800}, {0x880}, {0x900, 32}, {0x980, 32},
                            {0xB00, 40}, {0x186C}, {0x19A0}, {0x1A88}};

}  // namespace

void pgraph_reset(Chip& chip) {
    chip.pgraph.clear();
    chip.rdi.clear();
    chip.front_end.reset();
    chip.two_d.reset();
    chip.fifo.forget_objects();
}

uint32_t pgraph_read(Chip& chip, uint32_t offset) {
    switch (0x400000 + offset) {
        case 0x400700: chip.fifo.look(); return chip.fifo.busy() ? 1 : 0;
        case 0x400754: return rdi_read(chip);
        default: break;
    }
    if (!is_known(kKnown, offset)) chip.unknowns.access(0x400000 + offset, false, 0);
    return chip.pgraph.get(offset);
}

void pgraph_write(Chip& chip, uint32_t offset, uint32_t value) {
    switch (0x400000 + offset) {
        case kGraphStatusBits:
            // The game has dealt with the interrupt; a method that waits for that goes on. The source stays readable until the next one.
            chip.pgraph.drop(offset, value);
            chip.update_line();
            return chip.fifo.kick();
        case 0x400140: chip.pgraph.set(offset, value); return chip.update_line();
        case 0x400700: return;
        case kGraphSurface: chip.pgraph.set(offset, value); return chip.fifo.kick();
        case 0x40071C:
            // Bit 1: the display has taken a picture, the flip that waits for it goes on.
            if (value & 2) {
                const uint32_t surface = chip.pgraph.get(kGraphSurface);
                chip.pgraph.set_bits(kGraphSurface, 7u << 24, flip_next(flip_read(surface), surface) << 24);
                chip.display.flipped();
                chip.fifo.kick();
            }
            return;
        case kGraphFifo: return chip.fifo.call([&] { chip.pgraph.set(offset, value); });
        case 0x400754: return rdi_write(chip, value);
        case 0x400788:
            chip.fifo.call([&] { if (value & 1) context_load(chip); if (value & 2) context_store(chip); });
            return;                                                 // it reads as 0: done
        default: break;
    }
    if (!is_known(kKnown, offset)) chip.unknowns.access(0x400000 + offset, true, value);
    chip.pgraph.set(offset, value);
}

}  // namespace nue::legacy::xbox::gfx
