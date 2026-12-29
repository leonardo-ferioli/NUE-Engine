#include "transfer.hpp"

#include <algorithm>

namespace nue::legacy::dreamcast::system::holly {

void carry(machine::Bus& bus, uint32_t from, uint32_t to, uint32_t bytes, bool port) {
    if (!bytes) return;
    if (const uint8_t* there = bus.memory(from, bytes)) return bus.write_block(to, there, bytes);
    uint8_t part[2048];                                            // from a device, or across the end of main memory
    while (bytes) {
        const uint32_t count = std::min<uint32_t>(bytes, sizeof part);
        bus.read_block(from, part, count);
        bus.write_block(to, part, count);
        from += count;
        if (!port) to += count;
        bytes -= count;
    }
}

uint32_t room(uint32_t window, uint32_t address) {
    const uint32_t begin = 0x08000000u | (window >> 8 & 0x7Fu) << 20, end = 0x08100000u + ((window & 0x7Fu) << 20);
    return address >= begin && address < end ? end - address : 0;
}

}  // namespace nue::legacy::dreamcast::system::holly
