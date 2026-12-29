// PFIFO's registers. What they say is done in fifo/.
#include "device/chip.hpp"
#include "device/names.hpp"

namespace nue::legacy::xbox::gfx {
namespace {

// Only remembered: time slices, the runout area, cache 0, the words of cache 1 and the acquire of its semaphore. The caches are never seen filled here: a word is taken from
// the pushbuffer when it is executed.
constexpr Known kKnown[] = {{0x040, 4}, {0x080}, {0x100}, {0x140}, {0x210, 2}, {0x400}, {0x410}, {0x420}, {0x500, 4}, {0x1000}, {0x1050}, {0x1058}, {0x1200, 2}, {0x1210, 2}, {0x1220, 5},
                            {0x1240, 6}, {0x1258}, {0x1260, 5}, {0x1280}, {0x12A0, 4}, {0x1800, 256}};

constexpr uint32_t kEmpty = 0x10;

}  // namespace

void pfifo_reset(Chip& chip) {
    chip.pfifo.clear();
    chip.pfifo.set(0x2044, 0x0101FFFF);
    chip.pfifo.set(kFifoRamht, 0x03000100);                         // where the tables lie before a game says so: the table of handles at 0x10000, contexts at 0x11000
    chip.pfifo.set(kFifoRamfc, 0x00890110);
}

uint32_t pfifo_read(Chip& chip, uint32_t offset) {
    switch (0x2000 + offset) {
        case 0x2400: case 0x3214: return kEmpty;
        case kFifoDmaPush: {
            // After an error the pusher counts as busy until it is told to go on: the game's error routine tells by it that there is something to go on with.
            const uint32_t value = chip.pfifo.get(offset);
            return value | (chip.fifo.busy() || (value & 0x1000) ? 0x10 : 0);
        }
        default: break;
    }
    if (!is_known(kKnown, offset)) chip.unknowns.access(0x2000 + offset, false, 0);
    return chip.pfifo.get(offset);
}

void pfifo_write(Chip& chip, uint32_t offset, uint32_t value) {
    switch (0x2000 + offset) {
        case 0x2100: chip.pfifo.drop(offset, value); return chip.update_line();
        case 0x2140: chip.pfifo.set(offset, value); return chip.update_line();
        case 0x2400: case 0x3214: return;
        case 0x2500: chip.pfifo.set(offset, value & 1); return;    // bit 4, "still busy with it", is never seen
        case kFifoPut: chip.pfifo.set(offset, value & kAddressMask); return chip.fifo.kick();
        // The state of the pusher and what stops it: written between two methods, so that nothing runs any more when the store is over.
        case kFifoGet: value &= kAddressMask; [[fallthrough]];
        case kFifoDmaPush: if (0x2000 + offset == kFifoDmaPush) value &= ~0x110u; [[fallthrough]];
        case kFifoRamht: case kFifoRamfc: case kFifoMode: case kFifoPush0: case kFifoPush1: case kFifoDmaState: case kFifoDmaInstance: case kFifoSubroutine: case kFifoPull0:
            return chip.fifo.call([&] { chip.pfifo.set(offset, value); });
        default: break;
    }
    if (!is_known(kKnown, offset)) chip.unknowns.access(0x2000 + offset, true, value);
    chip.pfifo.set(offset, value);
}

}  // namespace nue::legacy::xbox::gfx
