// A cartridge image (.gb, .gbc): 80 bytes of header at 0100, and nothing else that says what is in it. Used by both consoles, by the recompiler's configuration and by ports. The maker's logo in the header is
// neither checked nor kept.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace nue::legacy::gb {

enum class MapperKind : uint8_t { none, mbc1, mbc1_multi, mbc2, mbc3, mbc30, mbc5, mbc6, mbc7, mmm01, huc1, huc3, tama5, camera, unknown };

struct Header {
    std::string title, manufacturer, licensee;                     // licensee: two characters of the new code, or the old one in hexadecimal
    uint8_t color_flag = 0, super_flag = 0, type = 0, rom_size_code = 0, ram_size_code = 0, destination = 0, version = 0;
    uint8_t header_checksum = 0;
    uint16_t global_checksum = 0;
    bool header_checksum_right = false, global_checksum_right = false;           // wrong ones are common in homebrew: a warning, no error
};

struct CartridgeInfo {
    Header header;
    MapperKind mapper = MapperKind::none;
    unsigned rom_banks = 2;                                        // of 16 KiB, a power of two
    uint32_t ram_bytes = 0;                                        // 512 for the half bytes inside an MBC2
    bool battery = false, clock = false, rumble = false, sensor = false;
    bool color = false, color_only = false, super = false;         // what the program was made for
    std::vector<std::string> warnings;
};

// `rom` is filled up with FF to a power of two of at least 32 KiB. False with a message when it is too short to be a cartridge.
bool read_cartridge(std::vector<uint8_t>& rom, CartridgeInfo* out, std::string* error);

// What a cartridge remembers, in the file format that emulators share (.sav): the bytes of its memory, then for a clock ten numbers of 32 bits and the time at which they were written.
struct ClockState { uint32_t seconds = 0, minutes = 0, hours = 0, days_low = 0, days_high = 0; uint32_t latched[5] = {}; int64_t written = 0; /* seconds since 1970; 0: not known */ };
bool read_save(const std::vector<uint8_t>& file, const CartridgeInfo& info, std::vector<uint8_t>* ram, ClockState* clock, std::string* error);
std::vector<uint8_t> write_save(const std::vector<uint8_t>& ram, const CartridgeInfo& info, const ClockState& clock);

}  // namespace nue::legacy::gb
