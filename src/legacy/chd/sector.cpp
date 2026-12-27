#include "libchdr_config.h"

#include "sector.hpp"

#include <array>
#include <cstring>

extern "C" void ecc_generate(uint8_t* sector);                     // libchdr/cdrom.h: the 276 bytes of error correction, of what is before them

namespace nue::legacy::chd {
namespace {

constexpr uint32_t kHeader = 12, kSubheader = 16, kMode1Data = 16, kMode2Data = 24;
constexpr uint32_t kMode1Check = 2064, kForm1Check = 2072, kCorrection = 2076;
constexpr uint8_t kSubmodeData = 0x08, kSubmodeForm2 = 0x20;

// The 32-bit code that finds errors: x^32 + x^31 + x^16 + x^15 + x^4 + x^3 + x + 1, lowest bit first.
constexpr std::array<uint32_t, 256> kCheck = [] {
    std::array<uint32_t, 256> table{};
    for (uint32_t i = 0; i < 256; ++i) {
        uint32_t v = i;
        for (int bit = 0; bit < 8; ++bit) v = v >> 1 ^ (v & 1 ? 0xD8018001u : 0u);
        table[i] = v;
    }
    return table;
}();

void write_check(uint8_t* sector, uint32_t begin, uint32_t end) {
    uint32_t v = 0;
    for (uint32_t i = begin; i < end; ++i) v = v >> 8 ^ kCheck[(v ^ sector[i]) & 0xFF];
    for (uint32_t i = 0; i < 4; ++i) sector[end + i] = uint8_t(v >> i * 8);
}

void write_header(uint8_t* out, uint32_t sector, uint8_t mode) {
    out[0] = out[11] = 0;
    std::memset(out + 1, 0xFF, 10);
    const disc::Position at = disc::position_of(sector);
    out[kHeader] = disc::to_bcd(at.minute);
    out[kHeader + 1] = disc::to_bcd(at.second);
    out[kHeader + 2] = disc::to_bcd(at.frame);
    out[kHeader + 3] = mode;
}

void write_subheader(uint8_t* out, uint8_t submode) {              // file, channel, submode, coding; twice
    std::memset(out + kSubheader, 0, 8);
    out[kSubheader + 2] = out[kSubheader + 6] = submode;
}

}  // namespace

uint32_t data_offset(const TrackInfo& track, const uint8_t frame[2352]) {
    switch (track.sector_bytes) {
        case 2352: {
            const uint8_t mode = frame[kHeader + 3] & 3;
            return (mode == 1 || mode == 2 ? mode : track.mode) == 2 ? kMode2Data : kMode1Data;
        }
        case 2336: return 8;                                       // the subheader is there
        default: return 0;                                         // 2048, or 2324 of form 2, of which these are the first
    }
}

void complete_sector(const TrackInfo& track, uint32_t sector, uint8_t data[2352]) {
    if (track.audio || track.sector_bytes == 2352) return;
    if (track.sector_bytes == 2336) {                              // all but the synchronization and the header
        std::memmove(data + kSubheader, data, 2336);
        write_header(data, sector, 2);
        return;
    }
    if (track.sector_bytes == 2324) {
        std::memmove(data + kMode2Data, data, 2324);
        write_header(data, sector, 2);
        write_subheader(data, kSubmodeForm2);
        std::memset(data + 2348, 0, 4);                            // the check of form 2 is optional, and 0 says that there is none
        return;
    }
    const uint32_t at = track.mode == 2 ? kMode2Data : kMode1Data;
    std::memmove(data + at, data, 2048);
    write_header(data, sector, track.mode);
    if (track.mode == 2) {
        write_subheader(data, kSubmodeData);
        write_check(data, kSubheader, kForm1Check);
    } else {
        write_check(data, 0, kMode1Check);
        std::memset(data + kMode1Check + 4, 0, 8);
    }
    static_assert(kForm1Check + 4 == kCorrection && kMode1Check + 12 == kCorrection);
    ecc_generate(data);
}

void empty_sector(uint8_t mode, uint32_t sector, uint8_t out[2352]) {
    TrackInfo track;
    track.mode = mode;
    track.sector_bytes = mode == 2 ? 2324 : 2048;
    std::memset(out, 0, 2352);
    complete_sector(track, sector, out);
}

}  // namespace nue::legacy::chd
