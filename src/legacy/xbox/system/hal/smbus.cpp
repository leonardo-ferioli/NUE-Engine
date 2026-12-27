#include "hal/smbus.hpp"
#include "ex/settings.hpp"

namespace nue::legacy::xbox::system::hal {
namespace {
// ADM1032: the board's temperature and the processor's, and who made it.
uint8_t read_sensor(Kernel& k, uint8_t command) {
    switch (command) {
    case 0x00: return kBoardDegrees;
    case 0x01: return kProcessorDegrees;
    case 0x02: case 0x03: return 0;                         // status, configuration
    case 0x04: return 8;                                    // conversions per second, as a code
    case 0xFE: case 0xFF: return 0x41;                      // manufacturer, revision
    default: k.log_once("xbox: reads register " + Kernel::hex(command, 2) + " of the temperature sensor"); return 0;
    }
}
}  // namespace

bool Smbus::read(Kernel& k, uint8_t address, uint8_t command, uint8_t& value) {
    switch (address & 0xFE) {
    case kSystemController: value = controller.read(k, command); return true;
    case kEncoder: value = encoder[command]; return true;
    case kSensor: value = read_sensor(k, command); return true;
    case kSettingsMemory: value = ex::Settings::of(k).bytes()[command]; return true;
    default: value = 0; return false;
    }
}
bool Smbus::write(X86Context& ctx, uint8_t address, uint8_t command, uint8_t value) {
    Kernel& k = Kernel::of(ctx);
    switch (address & 0xFE) {
    case kSystemController: controller.write(ctx, command, value); return true;
    case kEncoder: encoder[command] = value; return true;
    case kSensor: k.log_once("xbox: writes " + Kernel::hex(value, 2) + " to register " + Kernel::hex(command, 2) + " of the temperature sensor"); return true;
    case kSettingsMemory: ex::Settings::of(k).write(k, command, {&value, 1}); return true;
    default: return false;
    }
}

}  // namespace nue::legacy::xbox::system::hal
