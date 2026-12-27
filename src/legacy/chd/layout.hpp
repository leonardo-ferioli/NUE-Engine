// The tracks of a CD one after the other, with the sectors that the image leaves out: where each lies on the disc, and where in the image.
#pragma once

#include "nue_legacy/chd/chd.hpp"

namespace nue::legacy::chd {

struct Stretch {                                                   // logical sectors
    uint32_t begin = 0;                                            // of the pause before the track, index 0
    uint32_t first = 0;                                            // of the track itself, index 1
    uint32_t kept = 0, kept_end = 0;                               // what the image has: from its frame `image_frame` on
    uint32_t end = 0;                                              // where the next one begins
    uint32_t image_frame = 0;
};

// One for each track. False when they are more than a disc can have.
bool lay_out(const std::vector<TrackInfo>& tracks, std::vector<Stretch>* out);

}  // namespace nue::legacy::chd
