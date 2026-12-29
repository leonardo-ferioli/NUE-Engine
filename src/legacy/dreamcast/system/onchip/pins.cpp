#include "pins.hpp"

namespace nue::legacy::dreamcast::system::onchip {

// Two bits of PCTRA for each pin: the lower one makes it an output, the upper one takes away the resistor that otherwise pulls an input up.
//
// Pins 0 and 1 are tied together on the console's board, which is how its boot ROM knows the board: what one drives, the other one reads; when neither drives, one resistor is enough to pull both up.
// Pins 8 and 9 are the cable. What the others are connected to is written down nowhere: as inputs they read as 0.
uint32_t Pins::look(uint32_t, bool taken) {
    const uint32_t control = registers()[kPctra], written = registers()[kPdtra];
    if (!taken) return written;                                    // half of the register is written: the other half stays as it was written
    const auto output = [control](unsigned pin) { return (control >> 2 * pin & 1) != 0; };
    const auto pulled_up = [control](unsigned pin) { return (control >> (2 * pin + 1) & 1) == 0; };

    uint32_t outputs = 0;
    for (unsigned pin = 0; pin < 16; ++pin) outputs |= uint32_t(output(pin)) << pin;
    uint32_t inputs = uint32_t(wiring_.settings.cable) << 8;
    const bool tied = output(0) ? written & 1 : output(1) ? written >> 1 & 1 : pulled_up(0) || pulled_up(1);
    inputs |= tied ? 3u : 0u;
    return (written & outputs) | (inputs & ~outputs);
}

}  // namespace nue::legacy::dreamcast::system::onchip
