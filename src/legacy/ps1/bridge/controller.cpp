// A program reads and writes these registers with 8, 16 and 32 bits: psyq's libraries use 16 for I_STAT and I_MASK, others 32. An access that is narrower than the register reaches the bytes at its address.
#include "controller.hpp"

namespace nue::legacy::ps1 {

namespace {
constexpr uint32_t kBus = 0x1F801000, kRamSize = 0x1F801060, kStat = 0x1F801070, kMask = 0x1F801074, kPort2 = 0x1F802000, kPort2Bytes = 0x1000;

uint32_t lanes(uint32_t address, unsigned bytes) { return (bytes >= 4 ? 0xFFFFFFFFu : (1u << 8 * bytes) - 1) << 8 * (address & 3); }
}  // namespace

void Machine::Controller::add_to(mips::DeviceMap& map) {
    map.add(kBus, sizeof bus, *this, "bus configuration");
    map.add(kRamSize, 4, *this, "memory size");
    map.add(kStat, 8, *this, "interrupt controller");
    map.add(kPort2, kPort2Bytes, *this, "expansion port 2 (empty)");
    map.add(kCacheControl, 4, *this, "cache control");
}

uint32_t* Machine::Controller::kept(uint32_t address) {
    if (address - kBus < sizeof bus) return &bus[(address - kBus) / 4];
    if (address - kRamSize < 4) return &ram_size;
    if (address - kCacheControl < 4) return &cache;
    return nullptr;
}

uint64_t Machine::Controller::read(uint32_t address, unsigned bytes) {
    uint32_t value = 0;
    if (const uint32_t* r = kept(address)) value = *r;
    else if (address - kStat < 4) value = machine.status_;                   // the upper half of both has nothing behind it; the console gives what was on the bus before
    else if (address - kMask < 4) value = machine.mask_;
    else value = 0xFFFFFFFFu;                                                // nobody drives the lines of an empty port
    return (value & lanes(address, bytes)) >> 8 * (address & 3);
}

void Machine::Controller::write(uint32_t address, uint64_t value, unsigned bytes) {
    const uint32_t here = lanes(address, bytes), given = uint32_t(value) << 8 * (address & 3) & here;
    if (uint32_t* r = kept(address)) *r = (*r & ~here) | given;
    else if (address - kStat < 4) machine.acknowledge(given | ~here);
    else if (address - kMask < 4) machine.set_irq_mask(((machine.mask_ & ~here) | given) & kIrqLines);
}

}  // namespace nue::legacy::ps1
