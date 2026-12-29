// PMC: who the chip is, which blocks are switched on, and one interrupt line made of the interrupts of all blocks.
#include "device/chip.hpp"
#include "device/names.hpp"

namespace nue::legacy::xbox::gfx {
namespace {

constexpr uint32_t kChipId = 0x02A000A2;
constexpr uint32_t kSoftware = 0x80000000;
constexpr Known kKnown[] = {{0x000, 2}, {0x100}, {0x140}, {0x160}, {0x200}};

}  // namespace

uint32_t Chip::pending() const {
    const auto on = [](const Registers& block) { return (block.get(0x100) & block.get(0x140)) != 0; };
    return (on(pfifo) ? 1u << 8 : 0) | (on(pgraph) ? 1u << 12 : 0) | (on(pvideo) ? 1u << 16 : 0) | (on(ptimer) ? 1u << 20 : 0) | (on(pcrtc) ? 1u << 24 : 0) |
           (on(pbus) ? 1u << 28 : 0) | (pmc.get(0x100) & kSoftware);
}

// Computed inside the lock, so that of two threads that change something the later one has the last word. The host hears only of changes.
void Chip::update_line() {
    std::lock_guard<std::mutex> lock(line_mutex_);
    const uint32_t bits = pending(), enable = pmc.get(0x140);
    const bool up = ((enable & 1) && (bits & ~kSoftware)) || ((enable & 2) && (bits & kSoftware));
    if (up == line_) return;
    line_ = up;
    host.set_line(kIrqGfx, up);
}

uint32_t pmc_read(Chip& chip, uint32_t offset) {
    switch (offset) {
        case 0x000: return kChipId;
        case 0x100: chip.timer.check(); return chip.pending();
        default: break;
    }
    if (!is_known(kKnown, offset)) chip.unknowns.access(offset, false, 0);
    return chip.pmc.get(offset);
}

void pmc_write(Chip& chip, uint32_t offset, uint32_t value) {
    switch (offset) {
        case 0x000: return;                                         // also picks the byte order on other machines
        case 0x100: chip.pmc.set(0x100, value & kSoftware); return chip.update_line();      // the blocks' bits go away in the blocks
        case 0x140: chip.pmc.set(0x140, value); return chip.update_line();
        case 0x200: {
            // A block that is switched off forgets everything; programs that start the chip themselves do this to PGRAPH.
            const uint32_t off = chip.pmc.get(0x200) & ~value;
            chip.pmc.set(0x200, value);
            if (off & 1u << 8) chip.fifo.call([&] { chip.fifo.reset(); pfifo_reset(chip); });
            if (off & 1u << 12) chip.fifo.call([&] { pgraph_reset(chip); });
            return chip.update_line();
        }
        default: break;
    }
    if (!is_known(kKnown, offset)) chip.unknowns.access(offset, true, value);
    chip.pmc.set(offset, value);
}

}  // namespace nue::legacy::xbox::gfx
