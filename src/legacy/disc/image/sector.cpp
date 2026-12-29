#include "image/sector.hpp"

#include <cstring>
#include <utility>

namespace nue::legacy::disc {
namespace {

constexpr uint8_t kSubmodeData = 0x08, kSubmodeForm2 = 0x20;

void write_header(uint8_t* raw, uint32_t sector, uint8_t mode) {
    raw[0] = 0;
    std::memset(raw + 1, 0xFF, 10);
    raw[11] = 0;
    const Position at = position_of(sector);
    raw[12] = to_bcd(at.minute);
    raw[13] = to_bcd(at.second);
    raw[14] = to_bcd(at.frame);
    raw[15] = mode;
}

void write_subheader(uint8_t* raw, uint8_t submode) {
    std::memset(raw + kHeader, 0, 8);
    raw[kHeader + 2] = raw[kHeader + 6] = submode;
}

bool is_bcd(uint8_t v, uint8_t end) { return (v & 15) < 10 && (v >> 4) < 10 && from_bcd(v) < end; }

}  // namespace

bool has_sync(const uint8_t* sector) {
    static constexpr uint8_t kPattern[kSync] = {0, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0};
    return std::memcmp(sector, kPattern, kSync) == 0;
}

int32_t time_of_header(const uint8_t header[kHeader]) {
    if (!has_sync(header) || !is_bcd(header[12], 100) || !is_bcd(header[13], 60) || !is_bcd(header[14], 75)) return -1;
    return (int32_t(from_bcd(header[12])) * 60 + from_bcd(header[13])) * 75 + from_bcd(header[14]);
}

bool take_data(const SectorForm& form, const uint8_t* kept, uint8_t out[kDataBytes]) {
    if (form.kind == TrackKind::audio) return false;
    uint32_t at = 0;                                               // 2048 and 2324: nothing is before the data
    if (form.kept == 2336) at = 8;
    if (form.kept == kRawBytes) {
        if (!has_sync(kept)) return false;
        const uint8_t mode = kept[15] & 3;                         // the other bits belong to discs that were written in packets
        at = mode == 2 || (mode == 3 && form.kind == TrackKind::mode2) ? kSubheaderEnd : kHeader;
    }
    std::memcpy(out, kept + at, kDataBytes);
    return true;
}

void complete(const SectorForm& form, uint32_t sector, uint8_t raw[kRawBytes]) {
    if (form.kind == TrackKind::audio) {
        if (form.swapped) for (uint32_t i = 0; i < kRawBytes; i += 2) std::swap(raw[i], raw[i + 1]);
        return;
    }
    switch (form.kept) {
        case kRawBytes: return;
        case 2336:
            std::memmove(raw + kHeader, raw, 2336);
            write_header(raw, sector, 2);
            return;
        case 2324:
            std::memmove(raw + kSubheaderEnd, raw, 2324);
            std::memset(raw + kSubheaderEnd + 2324, 0, 4);         // the check of form 2 may be missing, and 0 says so
            write_header(raw, sector, 2);
            write_subheader(raw, kSubmodeForm2);
            return;
        default: {
            const bool mode2 = form.kind == TrackKind::mode2;
            const uint32_t at = mode2 ? kSubheaderEnd : kHeader;
            std::memmove(raw + at, raw, kDataBytes);
            std::memset(raw + at + kDataBytes, 0, kRawBytes - at - kDataBytes);                // no check and no error correction
            write_header(raw, sector, mode2 ? 2 : 1);
            if (mode2) write_subheader(raw, kSubmodeData);
        }
    }
}

void make_empty(TrackKind kind, uint32_t sector, uint8_t raw[kRawBytes]) {
    std::memset(raw, 0, kRawBytes);
    if (kind == TrackKind::audio) return;
    write_header(raw, sector, kind == TrackKind::mode2 ? 2 : 1);
    if (kind == TrackKind::mode2) write_subheader(raw, kSubmodeForm2);
}

}  // namespace nue::legacy::disc
