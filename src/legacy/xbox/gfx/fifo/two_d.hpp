// The classes beside the 3D class: 0x62 surfaces, 0x9F image blit, 0x4A solid rectangles, 0x39 copy of memory, and those that only hold a value for the others: 0x12 and
// 0x72 blend factors, 0x19 clip rectangle, 0x43 raster operation, 0x44 pattern. All of it runs where the FIFO runs.
#pragma once
#include "kelvin/front_end.hpp"

#include <array>

namespace nue::legacy::xbox::gfx {

struct Chip;

class TwoD {
public:
    explicit TwoD(Chip& chip) : chip_(chip) {}
    void method(uint32_t klass, uint32_t method, uint32_t value);
    // The pattern's first colour. The game's Direct3D has it at the end of every stretch of the pushbuffer it hands over and compares the register with its own count.
    void latch_fence(uint32_t value);
    void reset();

private:
    enum Class : uint32_t { kSurfaces, kBlit, kRectangle, kCopy, kBeta, kBeta4, kClip, kRop, kPattern, kClasses };
    struct Rectangle { int32_t x, y, width, height; };

    // two_d.cpp
    uint32_t get(Class c, uint32_t method) const { return registers_[c][method / 4 % kWords]; }
    KelvinState::Dma memory(uint32_t instance) const;
    // two_d_blit.cpp
    void image_blit();
    void solid_rectangle(Rectangle r, uint32_t color);
    bool blend(const Blit& b, uint32_t factor);
    // two_d_copy.cpp
    void copy_memory();
    bool copy_lines(uint32_t source, uint32_t source_pitch, uint32_t destination, uint32_t destination_pitch, uint32_t bytes, uint32_t lines);

    static constexpr uint32_t kWords = 0x800 / 4;
    Chip& chip_;
    std::array<std::array<uint32_t, kWords>, kClasses> registers_{};
    // Memory objects, by their place in instance memory; looked at again at every use, because a program may write them anew.
    uint32_t surface_source_ = kNoObject, surface_destination_ = kNoObject, copy_source_ = kNoObject, copy_destination_ = kNoObject;
    bool clipped_ = false;                                          // the blit has a clip rectangle bound
};

// Bytes per pixel of the formats of class 0x62; 0: not a format.
uint32_t pixel_bytes(uint32_t format);

}  // namespace nue::legacy::xbox::gfx
