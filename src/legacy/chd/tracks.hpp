// What the records of an image say of the disc: its tracks, and where they lie in the image.
#pragma once

#include "hunks.hpp"
#include "nue_legacy/chd/chd.hpp"

namespace nue::legacy::chd {

struct Contents {
    std::vector<TrackInfo> tracks;                                 // by number
    uint32_t frames = 0;                                           // of the image
    bool dvd = false;
    bool audio_little_endian = false;                              // the first images of GD-ROMs (CHGT) keep the samples as the disc does
};

// False with a message when the records do not describe a disc. `unit_bytes` and `logical_bytes`: the image's.
bool read_contents(const std::vector<Record>& records, uint32_t unit_bytes, uint64_t logical_bytes, Contents* out, std::string* error);

}  // namespace nue::legacy::chd
