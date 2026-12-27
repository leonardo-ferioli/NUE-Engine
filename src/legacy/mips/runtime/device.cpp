#include "nue_legacy/mips/device.hpp"

#include <algorithm>

namespace nue::legacy::mips {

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
    return 0;
}
void DeviceMap::write(uint32_t address, uint64_t value, unsigned bytes) const {
    if (Device* d = find(address)) return d->write(address, value, bytes);
    if (unclaimed) unclaimed(address, value, bytes, true);
}
Reg128 DeviceMap::read128(uint32_t address) const {
    if (Device* d = find(address)) return d->read128(address);
    if (unclaimed) unclaimed(address, 0, 16, false);
    return Reg128{};
}
void DeviceMap::write128(uint32_t address, const Reg128& value) const {
    if (Device* d = find(address)) return d->write128(address, value);
    if (unclaimed) unclaimed(address, value.u64[0], 16, true);
}

}  // namespace nue::legacy::mips
