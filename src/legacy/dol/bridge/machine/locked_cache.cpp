// The DMA between memory and the half of the data cache that a program locks, 16 KiB at 0xE0000000. The console queues up to 15 of these; here each is done at once, so
// the length of the queue (HID2, DMAQL) is always 0 and nobody waits.
#include "guest_impl.hpp"
#include "machine/numbers.hpp"

#include <cstring>

namespace nue::legacy::dol::bridge {

void GuestImpl::copy_locked_cache(uint32_t low) {
    constexpr uint32_t kTrigger = 0x2, kLoad = 0x10, kLine = 32;
    if (!(low & kTrigger)) return;                              // F, the flush of the queue, has nothing to do
    const uint32_t high = spr_[kDmau];
    uint32_t lines = (high & 0x1F) << 2 | (low >> 2 & 3);       // 7 bits in two registers; 0 means 128
    if (lines == 0) lines = 128;
    const uint32_t bytes = lines * kLine, cached = low & ~31u;
    uint8_t* const memory = ram_.at(high & ~31u, bytes);
    uint8_t* const cache = cached >> 28 == 0xE ? ram_.view(cached, bytes) : nullptr;
    if (!memory || !cache) {
        if (addresses_.first(cached >> 16))
            DOL_BRIDGE_LOG(NUE_LOG_ERROR, "a copy of %u bytes between the locked cache at %08x and %08x, where one of them ends", bytes, cached, high & ~31u);
        return;
    }
    if (low & kLoad) std::memcpy(cache, memory, bytes);
    else std::memcpy(memory, cache, bytes);
}

}  // namespace nue::legacy::dol::bridge
