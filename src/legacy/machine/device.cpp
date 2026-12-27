#include "nue_legacy/machine/device.hpp"
#include "nue_legacy/machine/endian.hpp"

#include <algorithm>

namespace nue::legacy::machine {

void Device::write_block(uint32_t address, const uint8_t* bytes, uint32_t count, bool big_endian) {
    uint32_t at = 0;
    for (; at + 4 <= count; at += 4) write(address + at, big_endian ? load_be<uint32_t>(bytes + at) : load_le<uint32_t>(bytes + at), 4);
    for (; at < count; ++at) write(address + at, bytes[at], 1);
}
void Device::read_block(uint32_t address, uint8_t* bytes, uint32_t count, bool big_endian) {
    uint32_t at = 0;
    for (; at + 4 <= count; at += 4) {
        const uint32_t v = uint32_t(read(address + at, 4));
        if (big_endian) store_be(bytes + at, v); else store_le(bytes + at, v);
    }
    for (; at < count; ++at) bytes[at] = uint8_t(read(address + at, 1));
}

void DeviceMap::add(uint32_t begin, uint32_t bytes, Device& device, const char* name) { ranges_.insert(ranges_.begin(), Range{begin, bytes, &device, name ? name : ""}); }
void DeviceMap::remove(Device& device) { std::erase_if(ranges_, [&](const Range& r) { return r.device == &device; }); }

Device* DeviceMap::find(uint32_t address) const {
    for (const Range& r : ranges_) if (address - r.begin < r.bytes) return r.device;
    return nullptr;
}
const char* DeviceMap::name_of(uint32_t address) const {
    for (const Range& r : ranges_) if (address - r.begin < r.bytes) return r.name;
    return "";
}

uint64_t DeviceMap::read(uint32_t address, unsigned bytes) const {
    if (Device* d = find(address)) return d->read(address, bytes);
    if (unclaimed) unclaimed(address, 0, bytes, false);
    return open_bus;
}
void DeviceMap::write(uint32_t address, uint64_t value, unsigned bytes) const {
    if (Device* d = find(address)) return d->write(address, value, bytes);
    if (unclaimed) unclaimed(address, value, bytes, true);
}
void DeviceMap::write_block(uint32_t address, const uint8_t* bytes, uint32_t count, bool big_endian) const {
    if (Device* d = find(address)) return d->write_block(address, bytes, count, big_endian);
    if (unclaimed) unclaimed(address, 0, count, true);
}
void DeviceMap::read_block(uint32_t address, uint8_t* bytes, uint32_t count, bool big_endian) const {
    if (Device* d = find(address)) return d->read_block(address, bytes, count, big_endian);
    if (unclaimed) unclaimed(address, 0, count, false);
    for (uint32_t i = 0; i < count; ++i) bytes[i] = uint8_t(open_bus);
}

}  // namespace nue::legacy::machine
