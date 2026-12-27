// Between the two picture processors. VDP1 walks a list of commands and draws into a frame buffer; VDP2 reads that buffer line by line, together with its own screens, and makes the picture. Each is a device of
// its own and is tested without the other.
#pragma once

#include <cstdint>

namespace nue::legacy::saturn::gfx {

// VDP1 as VDP2 sees it: the frame buffer that is shown now, 256 KiB, big-endian words as the chip keeps them.
class SpriteSource {
public:
    virtual ~SpriteSource() = default;
    virtual const uint8_t* shown() const = 0;
    virtual bool eight_bit() const = 0;                            // 1024 dots of a byte in a line, else 512 of 16 bits (TVMR)
    virtual bool rotated() const = 0;                              // the buffer is read through rotation parameter A
    virtual bool interlaced() const = 0;                           // FBCR DIE: the lines of one field
};

// One finished line, or the whole picture: what a program would see on the television. Colours as R, G, B, A bytes.
struct Picture {
    const uint8_t* rgba = nullptr;
    uint32_t width = 0, height = 0, stride = 0;                    // pixels; bytes from line to line
    bool blank = false;
    uint64_t frame = 0;
};
class PictureSink {                                                // raster::Screen behind it in a port, a comparison in a test
public:
    virtual ~PictureSink() = default;
    virtual void picture(const Picture& picture) = 0;              // at every vertical blank
};

}  // namespace nue::legacy::saturn::gfx
