// What the 3D class asks of the chip around it: objects of instance memory, the interrupt behind a method, the counters of the flips.
#include "device/chip.hpp"
#include "device/names.hpp"

namespace nue::legacy::xbox::gfx {

uint32_t Chip::find_object(uint32_t handle) {
    uint32_t context = 0;
    if (fifo.find_handle(handle, context)) return (context & 0xFFFF) << 4;
    if (handle && !fifo.direct()) unknowns.once("a memory object was bound that is not in the table of handles");
    return kNoObject;
}

// Three words: flags (class in the low 12 bits, the low 12 bits of the address in the high ones), limit, page. The bits that say which bus it lies on do not matter on a
// console with one memory; an address with the bit of the processor's window (0x80000000) is the same place.
KelvinState::Dma Chip::memory_object(uint32_t instance) {
    if (instance == kNoObject) return {0, fifo.direct() && host.ram().size() ? host.ram().size() - 1 : 0};
    const uint32_t flags = pramin.get(instance), limit = pramin.get(instance + 4), frame = pramin.get(instance + 8);
    return {((frame & 0xFFFFF000) | flags >> 20) & 0x07FFFFFF, limit};
}

void Chip::software_interrupt(uint32_t method, uint32_t parameter) {
    pgraph.set(kGraphTrappedAddress, (pfifo.get(kFifoPush1) & 0x1F) << 20 | fifo.subchannel() << 16 | method);
    pgraph.set(kGraphTrappedData, parameter);
    pgraph.set(kGraphSource, 1);                                    // "notification"
    fifo.hold(kGraphError);
    raise(pgraph, kGraphError);
}

void Chip::flip_counter(uint32_t method, uint32_t value) {
    const uint32_t shift = method == kFlipRead ? 24 : method == kFlipWrite ? 20 : 28;
    pgraph.set_bits(kGraphSurface, 7u << shift, value << shift);
}

void Chip::flip_increment() {
    const uint32_t surface = pgraph.get(kGraphSurface);
    pgraph.set_bits(kGraphSurface, 7u << 20, flip_next(flip_write(surface), surface) << 20);
}

void Chip::flip_stall() { fifo.stall(); }
void Chip::clear_value(uint32_t method, uint32_t value) { pgraph.set(method == kZetaClearValue ? kGraphZetaClear : kGraphColorClear, value); }

}  // namespace nue::legacy::xbox::gfx
