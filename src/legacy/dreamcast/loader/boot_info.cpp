#include "nue_legacy/dreamcast/loader/boot_info.hpp"

#include "nue_legacy/dreamcast/loader/disc.hpp"

#include <cstring>

namespace nue::legacy::dreamcast {
namespace {

// The spaces that fill a text up are not of it; nor are the zeros that some tools put instead.
std::string text(const uint8_t* at, size_t length) {
    while (length && (at[length - 1] == ' ' || at[length - 1] == 0)) --length;
    return std::string(reinterpret_cast<const char*>(at), length);
}
uint32_t hexadecimal(const std::string& digits, bool* right) {
    uint32_t v = 0;
    *right = !digits.empty();
    for (const char c : digits) {
        const int digit = c >= '0' && c <= '9' ? c - '0' : c >= 'A' && c <= 'F' ? c - 'A' + 10 : c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1;
        if (digit < 0) { *right = false; return v; }
        v = v << 4 | uint32_t(digit);
    }
    return v;
}

}  // namespace

uint16_t boot_info_checksum(const uint8_t* area) {
    uint32_t v = 0xFFFF;                                           // CRC-16 of x^16 + x^12 + x^5 + 1, highest bit first
    for (int i = 0x40; i < 0x50; ++i) {
        v ^= uint32_t(area[i]) << 8;
        for (int bit = 0; bit < 8; ++bit) v = v & 0x8000 ? v << 1 ^ 0x1021 : v << 1;
        v &= 0xFFFF;
    }
    return uint16_t(v);
}

bool parse_boot_info(const uint8_t* area, size_t bytes, BootInfo* out, std::string* error) {
    const auto fail = [&](const std::string& message) { if (error) *error = message; return false; };
    if (bytes < 256) return fail("a disc's description has 256 characters");
    if (std::memcmp(area, "SEGA SEGAKATANA", 15)) return fail("the boot area does not begin with the description of a Dreamcast disc");
    BootInfo info;
    info.hardware = text(area, 16);
    info.maker = text(area + 0x10, 16);
    // "ABCD GD-ROM1/1  ": the checksum, the medium, which disc of how many
    bool right = false;
    info.checksum = uint16_t(hexadecimal(std::string(reinterpret_cast<const char*>(area + 0x20), 4), &right));
    info.checksum_right = right && info.checksum == boot_info_checksum(area);
    const std::string device = text(area + 0x25, 11);
    const size_t slash = device.find('/');
    info.medium = device;
    if (slash != std::string::npos && slash > 0 && slash + 1 < device.size() && device[slash - 1] > '0' && device[slash - 1] <= '9' && device[slash + 1] > '0' && device[slash + 1] <= '9') {
        info.disc = unsigned(device[slash - 1] - '0');
        info.discs = unsigned(device[slash + 1] - '0');
        info.medium = text(area + 0x25, slash - 1);
    }
    info.areas = text(area + 0x30, 8);
    info.japan = area[0x30] == 'J';
    info.usa = area[0x31] == 'U';
    info.europe = area[0x32] == 'E';
    info.peripherals = hexadecimal(text(area + 0x38, 8), &right);
    info.product = text(area + 0x40, 10);
    info.version = text(area + 0x4A, 6);
    info.date = text(area + 0x50, 16);
    info.boot_file = text(area + 0x60, 16);
    info.company = text(area + 0x70, 16);
    info.title = text(area + 0x80, 128);
    info.windows_ce = (info.peripherals & kUsesWindowsCe) != 0 || info.boot_file == "0WINCEOS.BIN";
    *out = info;
    return true;
}

bool read_boot_info(GdDisc& disc, BootInfo* out, std::string* error) {
    uint8_t sector[disc::kDataBytes];
    if (disc.kind() == GdDisc::Kind::cd_audio || !disc.read_data(disc.boot_area(), sector)) {
        if (error) *error = disc.kind() == GdDisc::Kind::cd_audio ? "the disc has only sound" : "the boot area of the disc cannot be read";
        return false;
    }
    return parse_boot_info(sector, sizeof sector, out, error);
}

}  // namespace nue::legacy::dreamcast
