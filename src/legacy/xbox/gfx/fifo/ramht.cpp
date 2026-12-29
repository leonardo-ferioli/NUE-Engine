// The table of handles in instance memory: 8 bytes per entry, the handle and where its object lies. A game's Direct3D fills it itself, at the place the chip will look.
#include "device/chip.hpp"
#include "device/names.hpp"

namespace nue::legacy::xbox::gfx {

bool Fifo::find_handle(uint32_t handle, uint32_t& context) const {
    const uint32_t reg = chip_.pfifo.get(kFifoRamht), channel = chip_.pfifo.get(kFifoPush1) & 0x1F;
    const uint32_t table = (reg & 0x1F0) << 8, order = 12 + (reg >> 16 & 3), entries = (1u << order) / 8;
    // The handle folded into as many bits as the table's bytes need, less one; the channel in the high ones.
    const uint32_t bits = order - 1;
    uint32_t hash = 0;
    for (uint32_t h = handle; h; h >>= bits) hash ^= h & ((1u << bits) - 1);
    hash ^= channel << (bits - 4);
    const auto matches = [&](uint32_t n) {
        context = chip_.pramin.get(table + 8 * n + 4);
        return chip_.pramin.get(table + 8 * n) == handle && (context >> 31) && (context >> 24 & 0x1F) == channel;
    };
    if (hash < entries && matches(hash)) return true;
    // Where two handles fold into one place the second lies behind it; the chip searches some entries on, this one the whole table.
    for (uint32_t n = 0; n < entries; ++n) if (matches(n)) return true;
    context = 0;
    return false;
}

}  // namespace nue::legacy::xbox::gfx
