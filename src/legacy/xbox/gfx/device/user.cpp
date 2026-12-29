// USER: what a program may touch of its channel, 0x10000 per channel from 0x800000. The store to put is what sets the chip to work.
#include "device/chip.hpp"
#include "device/names.hpp"

namespace nue::legacy::xbox::gfx {
namespace {

// A channel that is not in the cache lies in its record in instance memory: put, get and reference are the first three words.
uint32_t record(const Chip& chip, uint32_t channel) { return ((chip.pfifo.get(kFifoRamfc) & 0x1FC) << 8) + channel * 0x40; }
bool present(const Chip& chip, uint32_t channel) { return (chip.pfifo.get(kFifoPush1) & 0x1F) == channel; }

}  // namespace

uint32_t user_read(Chip& chip, uint32_t offset) {
    const uint32_t channel = offset >> 16 & 0x7F, reg = offset & 0xFFFF;
    if (reg != 0x40 && reg != 0x44 && reg != 0x48) { chip.unknowns.access(0x800000 + offset, false, 0); return 0; }
    if (!present(chip, channel)) return chip.pramin.get(record(chip, channel) + reg - 0x40);
    chip.fifo.look();
    return chip.pfifo.get(kFifoPut + reg - 0x40);
}

void user_write(Chip& chip, uint32_t offset, uint32_t value) {
    const uint32_t channel = offset >> 16 & 0x7F, reg = offset & 0xFFFF;
    if (reg != 0x40 && reg != 0x44 && reg != 0x48) return chip.unknowns.access(0x800000 + offset, true, value);
    if (reg != 0x48) value &= kAddressMask;
    if (!present(chip, channel)) {
        // The console has one channel in use. The chip would take turns between several; this one keeps the store for when the game brings the channel in by itself.
        chip.pramin.set(record(chip, channel) + reg - 0x40, value);
        chip.instance_changes.fetch_add(1, std::memory_order_acq_rel);
        if (channel < 32) chip.pfifo.raise(kFifoPending, 1u << channel);
        return chip.unknowns.once("a channel that is not in the FIFO's cache was written to: it does not run");
    }
    switch (reg) {
        case 0x40: chip.pfifo.set(kFifoPut, value); return chip.fifo.kick();
        case 0x44: return chip.fifo.call([&] { chip.pfifo.set(kFifoGet, value); });
        default: chip.pfifo.set(kFifoReference, value); return;
    }
}

}  // namespace nue::legacy::xbox::gfx
