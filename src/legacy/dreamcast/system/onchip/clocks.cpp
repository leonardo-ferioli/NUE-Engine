#include "clocks.hpp"

namespace nue::legacy::dreamcast::system::onchip {

void Clocks::write(uint32_t address, uint32_t value) {
    registers()[address] = value;
    if (address == kFrqcr) {
        // Bits 8 to 6 divide the processor's clock, 5 to 3 that of the bus, 2 to 0 that of the devices on the chip: by 1, 2 and 4.
        if ((value & 0x1FF) != 0x00A) registers().refused(kFrqcr, 0, "the program chooses other clocks than 200, 100 and 50 MHz. Time goes on as before");
        return;
    }
    if (value & 0x80) registers().refused(kStbcr, 0, "the program chooses a sleep in which the clocks stand still too. `sleep` is the usual one here");
    if (value & 0x1C) registers().refused(kStbcr, 1, "the program switches parts of the chip off (timers, serial port or DMA controller). They go on here");
}

}  // namespace nue::legacy::dreamcast::system::onchip
