// Loads and stores at 0xC0000000 and above, where recompiled code asks: the write-gather pipe, registers, the views of memory without a cache, the locked cache.
#include "guest_impl.hpp"
#include "machine/numbers.hpp"

namespace nue::legacy::dol::bridge {
namespace {

// 0xC8000000 the EFB, 0xCC000000 the registers of both consoles, 0xCD000000 those of the Wii.
bool on_bus(uint32_t address) { return address - 0xC8000000u < 0x06000000u; }
uint32_t physical(uint32_t address) { return address & 0x3FFFFFFF; }

uint64_t get(const uint8_t* p, uint32_t bytes) {
    switch (bytes) {
        case 1: return *p;
        case 2: return ppc::from_be<uint16_t>(p);
        case 4: return ppc::from_be<uint32_t>(p);
        default: return ppc::from_be<uint64_t>(p);
    }
}
void put(uint8_t* p, uint64_t value, uint32_t bytes) {
    switch (bytes) {
        case 1: *p = uint8_t(value); return;
        case 2: ppc::to_be<uint16_t>(p, uint16_t(value)); return;
        case 4: ppc::to_be<uint32_t>(p, uint32_t(value)); return;
        default: ppc::to_be<uint64_t>(p, value);
    }
}

}  // namespace

uint64_t GuestImpl::load(uint32_t address, uint32_t bytes) {
    if (on_bus(address)) {
        const uint32_t at = physical(address);
        if (bytes <= 4) return bus_.read(at, bytes);
        const uint64_t high = bus_.read(at, 4);                 // a double: the bus of the registers is 32 bits wide
        return high << 32 | bus_.read(at + 4, 4);
    }
    if (const uint8_t* p = ram_.view(address, bytes)) return get(p, bytes);
    if (addresses_.first(address >> 16))
        DOL_BRIDGE_LOG(NUE_LOG_ERROR, "a load of %u bytes at %08x, where the console has nothing (LR %08x)", bytes, address, uint32_t(ctx_.lr));
    return 0;
}

void GuestImpl::store(uint32_t address, uint64_t value, uint32_t bytes) {
    // The whole page: some programs write next to the address of the SDK, and the console takes that, too.
    if ((address & ~0xFFFu) == kPipePage) return pipe_bytes(value, bytes);
    if (on_bus(address)) {
        const uint32_t at = physical(address);
        if (bytes <= 4) return bus_.write(at, uint32_t(value), bytes);
        bus_.write(at, uint32_t(value >> 32), 4);
        return bus_.write(at + 4, uint32_t(value), 4);
    }
    if (uint8_t* p = ram_.view(address, bytes)) return put(p, value, bytes);
    if (addresses_.first(address >> 16))
        DOL_BRIDGE_LOG(NUE_LOG_ERROR, "a store of %u bytes at %08x, where the console has nothing (LR %08x)", bytes, address, uint32_t(ctx_.lr));
}

}  // namespace nue::legacy::dol::bridge
