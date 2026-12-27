#include "hal/hal.hpp"
#include "hal/smbus.hpp"

namespace nue::legacy::xbox::system::hal {
namespace {
constexpr uint32_t kBootVideoMode = 356;                    // HalBootSMCVideoMode
constexpr uint8_t kScratchRegister = 0x1B, kRestartOnEjectRegister = 0x19;

NtStatus nobody(Kernel& k, uint8_t address) {
    k.log_once("xbox: no chip answers at " + Kernel::hex(address, 2) + " of the two-wire bus");
    return kStatusIoDeviceError;
}

// Two bytes are the register and the one behind it, the lower half first.
NtStatus HalReadSMBusValue(X86Context& ctx, uint8_t address, uint8_t command, uint8_t two, Guest<uint32_t> value) {
    Kernel& k = Kernel::of(ctx);
    Smbus& bus = k.state<Smbus>();
    uint8_t low = 0, high = 0;
    const bool there = bus.read(k, address, command, low) && (!two || bus.read(k, address, uint8_t(command + 1), high));
    *k.ptr(value) = uint32_t(low) | uint32_t(high) << 8;
    return there ? kStatusSuccess : nobody(k, address);
}
NtStatus HalWriteSMBusValue(X86Context& ctx, uint8_t address, uint8_t command, uint8_t two, uint32_t value) {
    Kernel& k = Kernel::of(ctx);
    Smbus& bus = k.state<Smbus>();
    if (!bus.write(ctx, address, command, uint8_t(value))) return nobody(k, address);
    if (two) bus.write(ctx, address, uint8_t(command + 1), uint8_t(value >> 8));
    return kStatusSuccess;
}
NtStatus HalWriteSMCScratchRegister(X86Context& ctx, uint32_t value) { return HalWriteSMBusValue(ctx, kSystemController, kScratchRegister, 0, value); }

// A tray that moves is told as open; the count says that something happened since the last time.
NtStatus HalReadSMCTrayState(X86Context& ctx, Guest<uint32_t> state, Guest<uint32_t> changes) {
    Kernel& k = Kernel::of(ctx);
    const SystemController& c = k.state<Smbus>().controller;
    *k.ptr(state) = c.tray == kTrayDisc || c.tray == kTrayEmpty ? c.tray : uint32_t(kTrayOpen);
    if (changes) *k.ptr(changes) = c.tray_changes;
    return kStatusSuccess;
}
// From now on the console starts again when its tray opens. There is no way back.
void HalEnableSecureTrayEject(X86Context& ctx) { HalWriteSMBusValue(ctx, kSystemController, kRestartOnEjectRegister, 0, 0); }
}  // namespace

void add_smbus(Kernel& k) {
    Exports& e = k.bridge.exports();
    NUE_XBOX_EXPORT(e, HalReadSMBusValue);
    NUE_XBOX_EXPORT(e, HalWriteSMBusValue);
    NUE_XBOX_EXPORT(e, HalWriteSMCScratchRegister);
    NUE_XBOX_EXPORT(e, HalReadSMCTrayState);
    NUE_XBOX_EXPORT(e, HalEnableSecureTrayEject);
    k.state<Smbus>().controller.tray = k.config.disc.empty() ? kTrayEmpty : kTrayDisc;
    *k.ptr<uint32_t>(k.add_variable(kBootVideoMode, 4)) = cable_of(k.config.av_pack);
}

}  // namespace nue::legacy::xbox::system::hal
