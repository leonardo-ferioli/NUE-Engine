// A device with registers in the guest's address space, and the map that finds it. The bridge owns the map and sends Host::device_read and device_write to it; each hardware
// module (graphics, sound, controllers, ...) is a Device that the console's program adds.
#pragma once

#include "nue_legacy/mips/registers.hpp"

#include <functional>
#include <vector>

namespace nue::legacy::mips {

class Device {
public:
    virtual ~Device() = default;
    // `address` is the physical one, `bytes` 1, 2, 4 or 8. Values travel in the low bits.
    virtual uint64_t read(uint32_t address, unsigned bytes) = 0;
    virtual void write(uint32_t address, uint64_t value, unsigned bytes) = 0;
    // 128-bit registers exist on the PlayStation 2 only.
    virtual Reg128 read128(uint32_t address) { Reg128 v = {}; v.u64[0] = read(address, 8); v.u64[1] = read(address + 8, 8); return v; }
    virtual void write128(uint32_t address, const Reg128& v) { write(address, v.u64[0], 8); write(address + 8, v.u64[1], 8); }
};

class DeviceMap {
public:
    // [begin, begin + bytes) belongs to `device`, which must outlive the map. The ranges added last win.
    void add(uint32_t begin, uint32_t bytes, Device& device, const char* name);
    void remove(Device& device);
    Device* find(uint32_t address) const;
    const char* name_of(uint32_t address) const;                       // "" when nobody has it

    // An access that no device claims: reads give 0. The handler is for logs and tests.
    std::function<void(uint32_t address, uint64_t value, unsigned bytes, bool write)> unclaimed;

    uint64_t read(uint32_t address, unsigned bytes) const;
    void write(uint32_t address, uint64_t value, unsigned bytes) const;
    Reg128 read128(uint32_t address) const;
    void write128(uint32_t address, const Reg128& value) const;

private:
    struct Range { uint32_t begin, bytes; Device* device; const char* name; };
    std::vector<Range> ranges_;
};

}  // namespace nue::legacy::mips
