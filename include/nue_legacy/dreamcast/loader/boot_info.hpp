// The description at the start of a disc's boot area: 256 characters that say what the disc is, for whom, and which file is the program.
#pragma once

#include "nue_legacy/dreamcast/dreamcast.hpp"

#include <cstddef>
#include <string>

namespace nue::legacy::dreamcast {

// BootInfo::peripherals.
enum Peripheral : uint32_t {
    kUsesWindowsCe = 1u << 0, kSupportsVga = 1u << 4,
    // what else can be plugged in
    kSupportsOther = 1u << 8, kSupportsVibration = 1u << 9, kSupportsMicrophone = 1u << 10, kSupportsMemory = 1u << 11,
    // what a controller must have
    kNeedsStandard = 1u << 12, kNeedsC = 1u << 13, kNeedsD = 1u << 14, kNeedsX = 1u << 15, kNeedsY = 1u << 16, kNeedsZ = 1u << 17, kNeedsSecondDirections = 1u << 18, kNeedsRightTrigger = 1u << 19,
    kNeedsLeftTrigger = 1u << 20, kNeedsStickX = 1u << 21, kNeedsStickY = 1u << 22, kNeedsSecondStickX = 1u << 23, kNeedsSecondStickY = 1u << 24,
    // other devices
    kSupportsGun = 1u << 25, kSupportsKeyboard = 1u << 26, kSupportsMouse = 1u << 27,
};

// Texts are as on the disc, without the spaces behind them.
struct BootInfo {
    std::string hardware, maker;                                   // SEGA SEGAKATANA, SEGA ENTERPRISES
    uint16_t checksum = 0;                                         // of product and version, as the disc says it
    bool checksum_right = false;                                   // and as it comes out. The console does not mind
    std::string medium;                                            // GD-ROM, CD-ROM, MIL CD
    unsigned disc = 1, discs = 1;                                  // this one, of how many
    bool japan = false, usa = false, europe = false;               // where the console may come from: Japan and Asia, North America, Europe
    std::string areas;                                             // the eight characters of that
    uint32_t peripherals = 0;                                      // Peripheral
    std::string product, version, date;                            // the date as YYYYMMDD
    std::string boot_file;                                         // usually 1ST_READ.BIN
    std::string company, title;
    bool windows_ce = false;                                       // the program is a Windows CE system: its bit, or its file's name. This layer does not run those
};

// `bytes` of the boot area, 256 at least. False with a message when it is no description of this console.
bool parse_boot_info(const uint8_t* area, size_t bytes, BootInfo* out, std::string* error = nullptr);
bool read_boot_info(GdDisc& disc, BootInfo* out, std::string* error = nullptr);

// What the four digits before the medium should be: a CRC over product and version (offsets 0x40 to 0x4F).
uint16_t boot_info_checksum(const uint8_t* area);

}  // namespace nue::legacy::dreamcast
