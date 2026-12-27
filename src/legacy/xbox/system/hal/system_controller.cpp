// Registers as public descriptions of the chip have them. One that it does not have reads as 0, as from the chip.
#include "hal/shutdown.hpp"
#include "hal/smbus.hpp"

namespace nue::legacy::xbox::system::hal {
namespace {
enum Command : uint8_t {
    kVersion = 0x01, kPower = 0x02, kTray = 0x03, kCable = 0x04, kFanMode = 0x05, kFanSpeed = 0x06, kLightMode = 0x07, kLights = 0x08, kProcessorHeat = 0x09, kBoardHeat = 0x0A,
    kEject = 0x0C, kInterruptDone = 0x0D, kSetError = 0x0E, kGetError = 0x0F, kFanNow = 0x10, kInterruptReason = 0x11, kRestartOnEject = 0x19, kInterrupts = 0x1A, kScratch = 0x1B,
};
constexpr char kVersionText[] = "P05";                      // of the boards that have the encoder in this layer
}  // namespace

uint8_t cable_of(uint32_t av_pack) {
    static constexpr uint8_t kCables[7] = {7, 6, 3, 0, 1, 2, 4};        // none, standard, RF, SCART, component, VGA, S-Video
    return av_pack < 7 ? kCables[av_pack] : 7;
}

uint8_t SystemController::read(Kernel& k, uint8_t command) {
    switch (command) {
    case kVersion: { const char c = kVersionText[version_at]; version_at = uint8_t((version_at + 1) % 3); return uint8_t(c); }
    case kTray: return tray;
    case kCable: return cable_of(k.config.av_pack);
    case kFanMode: return fan_mode;
    case kFanSpeed: case kFanNow: return fan_speed;
    case kLightMode: return light_mode;
    case kLights: return lights;
    case kProcessorHeat: return kProcessorDegrees;
    case kBoardHeat: return kBoardDegrees;
    case kGetError: return error;
    case kInterruptReason: return 0;                        // nobody presses the console's buttons
    case kScratch: return scratch;
    default: k.log_once("xbox: reads register " + Kernel::hex(command, 2) + " of the system controller"); return 0;
    }
}

void SystemController::write(X86Context& ctx, uint8_t command, uint8_t value) {
    Kernel& k = Kernel::of(ctx);
    switch (command) {
    case kVersion: version_at = value % 3; break;           // begins again
    case kPower:
        if (value & 0x80) leave(ctx, kHalt, false);         // off
        if (value & 0x41) leave(ctx, kReboot, false);       // reset, or off and on
        break;
    case kFanMode: fan_mode = value; break;
    case kFanSpeed: fan_speed = value; break;               // in fiftieths
    case kLightMode: light_mode = value; break;
    case kLights: lights = value; break;
    case kEject: {
        const uint8_t now = value == 0 ? kTrayOpen : k.config.disc.empty() ? kTrayEmpty : kTrayDisc;
        if (now == tray) break;
        tray = now;
        ++tray_changes;
        if (tray == kTrayOpen && restart_on_eject) leave(ctx, kReboot, false);
        break;
    }
    case kInterruptDone: break;
    case kSetError: error = value; break;
    case kRestartOnEject: restart_on_eject = value == 0; break;
    case kInterrupts: interrupts = value; break;
    case kScratch: scratch = value; break;
    default: k.log_once("xbox: writes " + Kernel::hex(value, 2) + " to register " + Kernel::hex(command, 2) + " of the system controller");
    }
}

}  // namespace nue::legacy::xbox::system::hal
