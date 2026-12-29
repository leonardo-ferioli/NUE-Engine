// PFB: the memory controller. A game asks it how much RAM there is, gives it the regions that are tiled for the depth buffer, and flushes the processor's writes through it.
#include "device/chip.hpp"

namespace nue::legacy::xbox::gfx {
namespace {

constexpr uint32_t kSize = 0x20C, kFlush = 0x410;
// Remembered only: 0x200, 0x204 configuration, 0x214 memory test, 0x240 eight tiled regions of four words, 0x300 and 0x324 compression of the depth buffer.
constexpr Known kKnown[] = {{0x100}, {0x140}, {0x200, 8}, {0x240, 32}, {0x300, 32}, {0x400, 5}};

}  // namespace

void pfb_reset(Chip& chip) {
    chip.pfb.set(0x200, 0x03070103);                                // four partitions
    chip.pfb.set(0x204, 0x11448000);
}

uint32_t pfb_read(Chip& chip, uint32_t offset) {
    if (offset == kSize) return chip.host.ram().size();
    if (offset == kFlush) return chip.pfb.get(kFlush) & ~0x10000u; // done before anyone can look: the chip reads the same memory as the processor
    if (!is_known(kKnown, offset)) chip.unknowns.access(0x100000 + offset, false, 0);
    return chip.pfb.get(offset);
}

void pfb_write(Chip& chip, uint32_t offset, uint32_t value) {
    if (offset == kSize) return;
    if (!is_known(kKnown, offset)) chip.unknowns.access(0x100000 + offset, true, value);
    chip.pfb.set(offset, value);
}

}  // namespace nue::legacy::xbox::gfx
