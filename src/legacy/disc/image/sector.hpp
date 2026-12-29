// The 2352 bytes of a sector: where its data are, and how a whole one is made of what an image keeps.
#pragma once

#include "nue_legacy/disc/disc.hpp"

namespace nue::legacy::disc {

inline constexpr uint32_t kSync = 12, kHeader = 16;                // the pattern that begins a data sector; the header behind it (time and mode) ends at 16
inline constexpr uint32_t kSubheaderEnd = 24;                      // mode 2: file, channel, submode, coding, twice

// What an image keeps of each sector of a track.
struct SectorForm {
    TrackKind kind = TrackKind::mode2;
    uint16_t kept = kRawBytes;                                     // 2048 the data; 2324 the data of mode 2 form 2; 2336 all but pattern and header; 2352 everything
    uint16_t stride = kRawBytes;                                   // from one sector to the next: 2448 when the subcode follows each
    bool swapped = false;                                          // audio with the high byte of a sample first
};

bool has_sync(const uint8_t* sector);
// The time that the header of a whole sector says, in sectors from 0:00:00; -1 when it is no data sector or no time.
int32_t time_of_header(const uint8_t header[kHeader]);

// From the bytes that the image keeps. False for audio, and for a whole sector that has no pattern: audio in a file of data.
bool take_data(const SectorForm& form, const uint8_t* kept, uint8_t out[kDataBytes]);
// The bytes that the image keeps are at the front of `raw`; the rest is made around them.
void complete(const SectorForm& form, uint32_t sector, uint8_t raw[kRawBytes]);
// One that no file has: silence, or a sector of a pause.
void make_empty(TrackKind kind, uint32_t sector, uint8_t raw[kRawBytes]);

}  // namespace nue::legacy::disc
