// A device with registers in the guest's address space, and the map that finds it. The console's bridge owns the map and sends every access there that is not plain memory; each hardware module (graphics,
// sound, controllers, ...) is a Device that the console's program adds.
#pragma once

#include <cstdint>
#include <functional>
#include <vector>

namespace nue::legacy::machine {

class Device {
public:
    virtual ~Device() = default;
    // `address` is the physical one (each console says what that is), `bytes` 1, 2 or 4. Values travel in the low bits, as numbers: byte order in memory is not the device's business. The eight bytes that the
    // SH-4 moves with a pair of floating point registers arrive as two accesses of four, the lower address first: the bridge cuts them.
    virtual uint64_t read(uint32_t address, unsigned bytes) = 0;
    virtual void write(uint32_t address, uint64_t value, unsigned bytes) = 0;
    // A whole transfer (DMA, a store queue): `count` bytes as they lie in guest memory. A device that takes a stream (the Dreamcast's tile accelerator) answers this itself; by default it is one access of
    // four bytes after the other, in the byte order of `big_endian`.
    virtual void write_block(uint32_t address, const uint8_t* bytes, uint32_t count, bool big_endian);
    virtual void read_block(uint32_t address, uint8_t* bytes, uint32_t count, bool big_endian);
};

class DeviceMap {
public:
    // [begin, begin + bytes) belongs to `device`, which must outlive the map. The ranges added last win.
    void add(uint32_t begin, uint32_t bytes, Device& device, const char* name);
    void remove(Device& device);
    Device* find(uint32_t address) const;
    const char* name_of(uint32_t address) const;                       // "" when nobody has it

    // An access that no device claims: reads give `open_bus`. The handler is for logs and tests.
    std::function<void(uint32_t address, uint64_t value, unsigned bytes, bool write)> unclaimed;
    uint64_t open_bus = 0;

    uint64_t read(uint32_t address, unsigned bytes) const;
    void write(uint32_t address, uint64_t value, unsigned bytes) const;
    // A whole transfer to or from the device that has `address` (Device::write_block, read_block). When nobody has it, `unclaimed` hears of it once, with the number of bytes, and a read gives bytes of `open_bus`.
    void write_block(uint32_t address, const uint8_t* bytes, uint32_t count, bool big_endian) const;
    void read_block(uint32_t address, uint8_t* bytes, uint32_t count, bool big_endian) const;

private:
    struct Range { uint32_t begin, bytes; Device* device; const char* name; };
    std::vector<Range> ranges_;
};

}  // namespace nue::legacy::machine
