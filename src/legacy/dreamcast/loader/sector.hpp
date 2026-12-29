// The parts of a CD's sector (ECMA-130; the subheader of mode 2 is that of CD-ROM XA): where the data lie in what an image keeps, the address in the header, and the rest of a sector around its data.
#pragma once

#include "nue_legacy/dreamcast/loader/disc.hpp"

namespace nue::legacy::dreamcast {

inline constexpr uint32_t kDataBytes = 2048, kRawBytes = 2352, kLargestSector = 2448;

bool known_sector_bytes(uint32_t bytes);
// Where the 2048 bytes of data begin in the bytes that a track of this kind keeps of a sector. A whole sector says its mode itself.
uint32_t data_offset(const TrackImage& track, const uint8_t* kept);
// The FAD in the header of a whole sector; 0 when it has none (audio, no synchronization, digits that are none).
uint32_t address_of(const uint8_t* sector);
// The whole sector of 2352 bytes out of the ones that the track keeps, which are at its beginning: synchronization, header, subheader, and the codes that find and correct errors. Audio, and what is whole already, stays.
void complete_sector(const TrackImage& track, uint32_t fad, uint8_t* sector);

}  // namespace nue::legacy::dreamcast
