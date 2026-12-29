// The sections of a stream: 00 00 01, a byte that says what follows, and the bytes until the next 00 00 01. H.264 annex B, MPEG-1, MPEG-2 and MPEG-4 have it in common.
#pragma once
#include <cstdint>
#include <span>

namespace nue::legacy::host_video {

struct Section {
    uint8_t code = 0;
    std::span<const uint8_t> body;                      // after the code. Zeros before the next start code are still in it: in MPEG-2 they may belong to the header
    std::span<const uint8_t> onwards;                   // the stream from this start code on
};

class StartCodes {
public:
    explicit StartCodes(std::span<const uint8_t> stream);
    bool next(Section& out);                            // false: no further one

private:
    std::span<const uint8_t> stream_;
    size_t at_;                                         // of the next 00 00 01, or the end
};

}  // namespace nue::legacy::host_video
