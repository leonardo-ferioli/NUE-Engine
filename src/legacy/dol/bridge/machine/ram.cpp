#include "machine/ram.hpp"
#include "machine/numbers.hpp"

namespace nue::legacy::dol::bridge {
namespace {
bool inside(uint32_t offset, uint32_t bytes, uint32_t size) { return offset < size && bytes <= size - offset; }
}  // namespace

uint8_t* Ram::at(uint32_t physical, uint32_t bytes) {
    physical &= 0x3FFFFFFF;
    if (inside(physical, bytes, first_)) return base_ + kMemory1 + physical;
    if (inside(physical - 0x10000000, bytes, second_)) return base_ + kMemory2 + (physical - 0x10000000);
    return nullptr;
}

uint8_t* Ram::view(uint32_t address, uint32_t bytes) {
    const uint32_t offset = address & 0x0FFFFFFF;
    switch (address >> 28) {
        case 0xC: return inside(offset, bytes, first_) ? base_ + kMemory1 + offset : nullptr;
        case 0xD: return inside(offset, bytes, second_) ? base_ + kMemory2 + offset : nullptr;
        case 0xE: return inside(offset, bytes, kLockedCacheBytes) ? base_ + kLockedCache + offset : nullptr;
        default: return nullptr;
    }
}

}  // namespace nue::legacy::dol::bridge
