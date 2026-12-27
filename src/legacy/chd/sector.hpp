// The parts of a CD's sector: where the data lie in what an image keeps, and the rest of the sector around them (ECMA-130; the subheader of mode 2 is that of CD-ROM XA).
#pragma once

#include "nue_legacy/chd/chd.hpp"

namespace nue::legacy::chd {

// Where the 2048 bytes of data begin in what read_frame() gave. A whole sector says its mode itself; when it does not (a pause without a header), the track's counts.
uint32_t data_offset(const TrackInfo& track, const uint8_t frame[2352]);

// A sector without data, as the pauses of a data track have them: mode 1 with zeros, or an empty one of mode 2 form 2.
void empty_sector(uint8_t mode, uint32_t sector, uint8_t out[2352]);

}  // namespace nue::legacy::chd
