// The two-wire bus of the board. A title reads through it which cable is plugged in, whether the tray has a disc, and how warm it is, and it lights the ring at the front. The
// addresses are the ones of the exports: twice the chip's number, the lowest bit for reading.
#pragma once
#include "kernel.hpp"

#include <array>

namespace nue::legacy::xbox::system::hal {

enum SmbusAddress : uint8_t { kSystemController = 0x20, kEncoder = 0x8A, kSensor = 0x98, kSettingsMemory = 0xA8 };
enum TrayState : uint8_t { kTrayOpen = 0x10, kTrayEmpty = 0x40, kTrayDisc = 0x60 };

inline constexpr uint8_t kProcessorDegrees = 45, kBoardDegrees = 38;                // Celsius: a console that has run for a while

// The PIC that is awake while the console is off.
struct SystemController {
    uint8_t version_at = 0;                                                         // which of the three characters comes next
    uint8_t fan_mode = 0, fan_speed = 10, light_mode = 0, lights = 0, error = 0, scratch = 0, interrupts = 1;
    uint8_t tray = kTrayDisc;
    uint32_t tray_changes = 0;
    bool restart_on_eject = false;

    uint8_t read(Kernel& k, uint8_t command);
    void write(X86Context& ctx, uint8_t command, uint8_t value);
};

struct Smbus {
    SystemController controller;
    std::array<uint8_t, 256> encoder{};                                             // registers of the Conexant chip: what was written comes back

    // One register. False: no chip has that address.
    bool read(Kernel& k, uint8_t address, uint8_t command, uint8_t& value);
    bool write(X86Context& ctx, uint8_t address, uint8_t command, uint8_t value);
};

// The controller's numbers for the cables are not those of AvSendTVEncoderOption, which SystemConfig::av_pack has.
uint8_t cable_of(uint32_t av_pack);

}  // namespace nue::legacy::xbox::system::hal
