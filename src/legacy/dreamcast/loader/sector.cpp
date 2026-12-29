#include "sector.hpp"

#include <array>
#include <cstring>

namespace nue::legacy::dreamcast {
namespace {

constexpr uint32_t kHeader = 12, kSubheader = 16, kMode1Data = 16, kMode2Data = 24;
constexpr uint32_t kMode1Check = 2064, kForm1Check = 2072, kParityP = 2076;
constexpr uint8_t kSubmodeData = 0x08, kSubmodeForm2 = 0x20;

// The code that finds errors: x^32 + x^31 + x^16 + x^15 + x^4 + x^3 + x + 1, lowest bit first.
constexpr std::array<uint32_t, 256> kCheck = [] {
    std::array<uint32_t, 256> table{};
    for (uint32_t i = 0; i < 256; ++i) {
        uint32_t v = i;
        for (int bit = 0; bit < 8; ++bit) v = v >> 1 ^ (v & 1 ? 0xD8018001u : 0u);
        table[i] = v;
    }
    return table;
}();

// The codes that correct them count in the field of 256 elements with x^8 + x^4 + x^3 + x^2 + 1.
constexpr uint8_t twice(uint8_t v) { return uint8_t(v << 1 ^ (v & 0x80 ? 0x1D : 0)); }
constexpr std::array<uint8_t, 256> kThird = [] {                   // divided by x + 1
    std::array<uint8_t, 256> table{};
    for (uint32_t i = 0; i < 256; ++i) table[twice(uint8_t(i)) ^ i] = uint8_t(i);
    return table;
}();

void write_check(uint8_t* sector, uint32_t begin, uint32_t end) {
    uint32_t v = 0;
    for (uint32_t i = begin; i < end; ++i) v = v >> 8 ^ kCheck[(v ^ sector[i]) & 0xFF];
    for (uint32_t i = 0; i < 4; ++i) sector[end + i] = uint8_t(v >> i * 8);
}

// The two bytes at the end of each line are chosen so that the line adds up to 0, and also when every byte is first multiplied by the power of x that counts the bytes after it. `position`: of byte i of a line, from the
// header on; the code of mode 2 sees zeros in place of the header.
template <class Position> void write_parity(uint8_t* sector, uint32_t lines, uint32_t length, const Position& position) {
    const bool mode2 = sector[kHeader + 3] == 2;
    for (uint32_t line = 0; line < lines; ++line) {
        uint8_t sum = 0, weighted = 0;
        for (uint32_t i = 0; i < length; ++i) {
            const uint32_t at = position(line, i);
            const uint8_t byte = mode2 && at < 4 ? uint8_t(0) : sector[kHeader + at];
            sum = uint8_t(sum ^ byte);
            weighted = uint8_t(twice(weighted) ^ byte);
        }
        const uint8_t first = kThird[twice(twice(weighted)) ^ sum];
        sector[kHeader + position(line, length)] = first;
        sector[kHeader + position(line, length + 1)] = uint8_t(first ^ sum);
    }
}
void write_correction(uint8_t* sector) {
    write_parity(sector, 86, 24, [](uint32_t line, uint32_t i) { return line + 86 * i; });                                                             // P: columns
    write_parity(sector, 52, 43, [](uint32_t line, uint32_t i) { return i < 43 ? (86 * (line / 2) + line % 2 + 88 * i) % 2236 : 2236 + line + 52 * (i - 43); });       // Q: diagonals, over P too
}

void write_header(uint8_t* out, uint32_t fad, uint8_t mode) {
    out[0] = out[11] = 0;
    std::memset(out + 1, 0xFF, 10);
    out[kHeader] = disc::to_bcd(uint8_t(fad / 75 / 60));           // a GD-ROM has 122 minutes: from the hundredth on the first digit is more than 9 (A0, A1)
    out[kHeader + 1] = disc::to_bcd(uint8_t(fad / 75 % 60));
    out[kHeader + 2] = disc::to_bcd(uint8_t(fad % 75));
    out[kHeader + 3] = mode;
}
void write_subheader(uint8_t* out, uint8_t submode) {              // file, channel, submode, coding; twice
    std::memset(out + kSubheader, 0, 8);
    out[kSubheader + 2] = out[kSubheader + 6] = submode;
}
bool synchronized(const uint8_t* sector) {
    if (sector[0] || sector[11]) return false;
    for (int i = 1; i < 11; ++i) if (sector[i] != 0xFF) return false;
    return true;
}

}  // namespace

bool known_sector_bytes(uint32_t bytes) { return bytes == 2048 || bytes == 2324 || bytes == 2336 || bytes == kRawBytes || bytes == kLargestSector; }

uint32_t data_offset(const TrackImage& track, const uint8_t* kept) {
    if (track.sector_bytes >= kRawBytes) {
        const uint8_t said = synchronized(kept) ? kept[kHeader + 3] : uint8_t(0);
        return (said == 1 || said == 2 ? said : track.mode) == 2 ? kMode2Data : kMode1Data;
    }
    return track.sector_bytes == 2336 ? 8 : 0;                     // behind the subheader; nothing before them in the others
}

uint32_t address_of(const uint8_t* sector) {
    if (!synchronized(sector)) return 0;
    const uint8_t* at = sector + kHeader;
    for (int i = 0; i < 3; ++i) if ((at[i] & 15) > 9 || at[i] >> 4 > (i ? 9 : 12)) return 0;
    const uint32_t minute = disc::from_bcd(at[0]), second = disc::from_bcd(at[1]), frame = disc::from_bcd(at[2]);
    if (second > 59 || frame > 74 || (at[3] != 1 && at[3] != 2)) return 0;
    return (minute * 60 + second) * 75 + frame;
}

void complete_sector(const TrackImage& track, uint32_t fad, uint8_t* sector) {
    if (track.audio || track.sector_bytes >= kRawBytes) return;
    if (track.sector_bytes == 2336) {                              // all but the synchronization and the header
        std::memmove(sector + kSubheader, sector, 2336);
        write_header(sector, fad, 2);
        return;
    }
    if (track.sector_bytes == 2324) {
        std::memmove(sector + kMode2Data, sector, 2324);
        write_header(sector, fad, 2);
        write_subheader(sector, kSubmodeForm2);
        std::memset(sector + 2348, 0, 4);                          // the check of form 2 is optional: 0 says that there is none
        return;
    }
    const bool mode2 = track.mode == 2;
    std::memmove(sector + (mode2 ? kMode2Data : kMode1Data), sector, kDataBytes);
    write_header(sector, fad, mode2 ? 2 : 1);
    if (mode2) {
        write_subheader(sector, kSubmodeData);
        write_check(sector, kSubheader, kForm1Check);
    } else {
        write_check(sector, 0, kMode1Check);
        std::memset(sector + kMode1Check + 4, 0, 8);
    }
    static_assert(kForm1Check + 4 == kParityP && kMode1Check + 12 == kParityP);
    write_correction(sector);
}

}  // namespace nue::legacy::dreamcast
