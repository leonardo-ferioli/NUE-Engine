// Configuration space of the devices on the board. A title's libraries look for the audio processor and the network controller here, and nxdk's work out the processor's speed. The
// devices are where memory_map.hpp has them: an address that is written comes back, and moves nothing.
#include "hal/hal.hpp"

#include <array>
#include <cstring>
#include <map>

namespace nue::legacy::xbox::system::hal {
namespace {

struct Range { uint8_t number; uint32_t address, size; };                       // a base address register; bit 0 of the address: ports, bit 3: may be fetched ahead
struct PciDevice {
    uint8_t bus, device, function;
    uint16_t id;
    uint8_t revision;
    uint32_t kind;                                                              // class, subclass, interface
    uint32_t line;                                                              // of interrupts; 0: none
    Range ranges[3];
};
constexpr uint32_t kPorts = 1, kPrefetch = 8, kVendor = 0x10DE, kSpeed = 0x6C, kMemorySize = 0x84;
constexpr PciDevice kDevices[] = {
    {0, 0, 0, 0x02A5, 0xA1, 0x060000, 0, {}},                                   // host bridge
    {0, 0, 3, 0x02A6, 0xA1, 0x050000, 0, {}},                                   // memory controller
    {0, 1, 0, 0x01B2, 0xD4, 0x060100, 0, {{0, 0x8000 | kPorts, 256}}},          // bridge to the slow devices, with the power management timer
    {0, 1, 1, 0x01B4, 0xD1, 0x0C0500, kIrqSmbus, {{1, 0xC000 | kPorts, 16}, {2, 0xC200 | kPorts, 32}}},
    {0, 2, 0, 0x01C2, 0xD4, 0x0C0310, kIrqUsb0, {{0, kUsb0Base, kUsbSize}}},
    {0, 3, 0, 0x01C2, 0xD4, 0x0C0310, kIrqUsb1, {{0, kUsb1Base, kUsbSize}}},
    {0, 4, 0, 0x01C3, 0xD2, 0x020000, kIrqNet, {{0, kNetBase, kNetSize}, {1, 0xE000 | kPorts, 8}}},
    {0, 5, 0, 0x01B0, 0xD2, 0x040100, kIrqApu, {{0, kApuBase, kApuSize}}},
    {0, 6, 0, 0x01B1, 0xD2, 0x040100, kIrqAc97, {{0, 0xD000 | kPorts, 256}, {1, 0xD200 | kPorts, 128}, {2, kAc97Base, kAc97Size}}},
    {0, 9, 0, 0x01BC, 0xD2, 0x01018A, kIrqIde, {{4, 0xFF60 | kPorts, 16}}},
    {0, 30, 0, 0x01B7, 0xA1, 0x060400, 0, {}},                                  // bridge to bus 1
    {1, 0, 0, 0x02A0, 0xA1, 0x030000, kIrqGfx, {{0, kGfxBase, kGfxSize}, {1, kWriteCombined | kPrefetch, kWriteCombinedSize}}},
};

using Space = std::array<uint8_t, 256>;
uint32_t get(const Space& s, uint32_t at) { uint32_t v; std::memcpy(&v, &s[at], 4); return v; }
void put(Space& s, uint32_t at, uint32_t v) { std::memcpy(&s[at], &v, 4); }
constexpr uint32_t base_register(uint32_t number) { return 0x10 + 4 * number; }

Space describe(const PciDevice& d, uint32_t ram_bytes) {
    Space s{};
    put(s, 0x00, kVendor | uint32_t(d.id) << 16);
    put(s, 0x04, 0x02800000 | (d.ranges[0].size ? 7u : 6u));                    // answers, may be bus master
    put(s, 0x08, d.revision | d.kind << 8);
    for (const Range& r : d.ranges) if (r.size) put(s, base_register(r.number), r.address);
    if (d.device <= 1 && d.bus == 0) s[0x0E] = 0x80;                            // more functions than one
    if (d.line) { s[0x3C] = uint8_t(d.line); s[0x3D] = 1; }
    if (d.id == 0x02A5) put(s, kMemorySize, (ram_bytes / (16u << 20) - 1) << 24 | 0xFFFFFF);
    if (d.id == 0x02A6) put(s, kSpeed, 8u << 8 | 1);                            // the front side bus: 16.67 MHz times 8, through 1
    if (d.id == 0x01B7) {
        s[0x0E] = 1;
        put(s, 0x18, 0x00010100);                                               // from bus 0 to bus 1
        put(s, 0x20, (kGfxBase + kGfxSize - (1u << 20)) | kGfxBase >> 16);      // the memory behind it: first and last MiB
        put(s, 0x24, (kWriteCombined + kWriteCombinedSize - (1u << 20)) | kWriteCombined >> 16);
    }
    return s;
}

struct Pci {
    std::map<uint32_t, Space> spaces;                                           // by bus, device and function
    static uint32_t key(uint32_t bus, uint32_t device, uint32_t function) { return bus << 8 | device << 3 | function; }
};
Pci& pci(Kernel& k) {
    Pci& p = k.state<Pci>();
    if (p.spaces.empty()) for (const PciDevice& d : kDevices) p.spaces[Pci::key(d.bus, d.device, d.function)] = describe(d, k.memory().ram_bytes());
    return p;
}

// Whoever writes all ones to a base address register learns the size from what comes back.
void write(const PciDevice& d, Space& s, uint32_t at, uint32_t value) {
    if (at == 0x00 || at == 0x08) return;
    if (at == 0x0C) value = (value & 0xFF00FFFF) | (get(s, at) & 0x00FF0000);   // the kind of header stays
    if (at >= 0x10 && at < 0x28 && d.id != 0x01B7) {
        uint32_t kept = 0;
        for (const Range& r : d.ranges) if (r.size && base_register(r.number) == at) kept = (value & ~(r.size - 1)) | (r.address & (r.address & kPorts ? 3u : 15u));
        value = kept;
    }
    put(s, at, value);
}

// `slot`: the device in the lower five bits, its function above. Nobody there: all ones, as the bus gives.
void HalReadWritePCISpace(X86Context& ctx, uint32_t bus, uint32_t slot, uint32_t at, uint32_t buffer, uint32_t length, uint8_t to_device) {
    Kernel& k = Kernel::of(ctx);
    const uint32_t key = Pci::key(bus & 0xFF, slot & 31, slot >> 5 & 7);
    Pci& p = pci(k);
    const auto space = p.spaces.find(key);
    uint8_t* const bytes = k.ptr<uint8_t>(buffer);
    if (space == p.spaces.end()) {
        if (!to_device) std::memset(bytes, 0xFF, length);
        return;
    }
    if (!to_device) {
        for (uint32_t n = 0; n < length; ++n) bytes[n] = space->second[(at + n) & 0xFF];
        return;
    }
    const PciDevice* device = nullptr;
    for (const PciDevice& d : kDevices) if (Pci::key(d.bus, d.device, d.function) == key) device = &d;
    for (uint32_t n = 0; n < length;) {                                         // by the words of the space
        const uint32_t word = (at + n) & 0xFC;
        uint32_t value = get(space->second, word);
        for (uint32_t byte = (at + n) & 3; byte < 4 && n < length; ++byte, ++n) value = (value & ~(0xFFu << 8 * byte)) | uint32_t(bytes[n]) << 8 * byte;
        write(*device, space->second, word, value);
    }
}
}  // namespace

void add_pci(Exports& e) { NUE_XBOX_EXPORT(e, HalReadWritePCISpace); }

}  // namespace nue::legacy::xbox::system::hal
