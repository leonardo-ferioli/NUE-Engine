#include "xe/xe.hpp"

#include <cstring>

namespace nue::legacy::xbox::system::xe {
namespace {
constexpr uint32_t kEepromKey = 321, kHardwareInfo = 322, kHardDiskKey = 323, kKernelVersion = 324, kSignatureKey = 325, kImageFileName = 326, kLanKey = 353, kAlternateSignatureKeys = 354,
                   kPublicKeyData = 355;

struct HardwareInfo { uint32_t Flags; uint8_t GpuRevision, McpRevision, Reserved[2]; };             // Flags: 1 a hub inside for the pads, 2 development kit, 8 arcade
struct KernelVersion { uint16_t Major, Minor, Build, Qfe; };

// The kernel's name for it: a device and a path on it.
std::string image_path(const SystemConfig& c) {
    std::string path = c.executable.starts_with('\\') ? c.executable : "\\Device\\CdRom0\\" + c.executable;
    for (char& letter : path) if (letter == '/') letter = '\\';
    return path;
}
}  // namespace

void add_identity(Kernel& k) {
    const SystemConfig& c = k.config;
    const auto key = [&](uint32_t ordinal, std::span<const uint8_t> bytes) { std::memcpy(k.ptr<uint8_t>(k.add_variable(ordinal, uint32_t(bytes.size()))), bytes.data(), bytes.size()); };
    key(kEepromKey, c.eeprom_key);
    key(kHardDiskKey, c.hard_disk_key);
    key(kSignatureKey, c.signature_key);
    key(kLanKey, c.lan_key);
    key(kAlternateSignatureKeys, c.alternate_signature_keys);
    key(kPublicKeyData, c.public_key);
    *k.ptr<HardwareInfo>(k.add_variable(kHardwareInfo, sizeof(HardwareInfo))) = {0, 0xA2, 0xD4, {}};       // a console that was sold; the graphics chip's first register says A2 too
    *k.ptr<KernelVersion>(k.add_variable(kKernelVersion, sizeof(KernelVersion))) = {1, 0, 5838, 1};        // one of the last
    k.add_text(kImageFileName, image_path(c));
}

}  // namespace nue::legacy::xbox::system::xe
