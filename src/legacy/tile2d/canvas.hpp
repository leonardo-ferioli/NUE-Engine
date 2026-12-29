// The line of the objects while it is put together: eight pixels at a time, a byte for each in a word of 64 bits. 128 objects can have thousands of pixels on a line, most of
// which lie behind others, and which ones follows no pattern that a processor could guess: asking for each by itself took several times as long.
#pragma once
#include "nue_legacy/tile2d/line.hpp"

#include <array>
#include <cstdint>
#include <cstring>

namespace nue::legacy::tile2d {

// Masks have the highest bit of a byte, or nothing; the leftmost pixel is the lowest byte.
inline constexpr uint64_t kBytes = 0x0101010101010101ull, kMasks = 0x8080808080808080ull;
inline uint64_t mask_of_numbers(uint64_t numbers) { return (((numbers & ~kMasks) + ~kMasks) | numbers) & kMasks; }           // where they are not 0
inline uint64_t choose(uint64_t mask, uint64_t there, uint64_t elsewhere) {
    const uint64_t whole = (mask >> 7) * 0xFF;
    return (there & whole) | (elsewhere & ~whole);
}

// What all pixels of an object have in common.
struct Brush {
    uint32_t priority = 0;
    uint8_t alpha = 0;
    bool window = false, blended = false, mosaic = false;
    bool holes_raise = false;                                                       // Game Boy Advance (ObjectRules::order_by_priority)
};

class Canvas {
public:
    // `holds`: finish() will ask for mosaic across the line, which wants to know who touched a pixel last, holes included.
    Canvas(ObjectLine& line, bool holds) : line_(line), holds_(holds) {
        line_.fill(ObjectPixel{});
        front_.fill(kNothing);
        last_.fill(kNothing);
        window_.fill(0);
    }

    // Eight pixels from `x` on, -7 to 255; `inside` are those that are meant, all on the screen. false: whatever the object has there, nothing changes.
    bool has_room(const Brush& brush, int32_t x, uint64_t inside) const { return brush.window || (lower(brush, load(front_, x)) & inside); }
    // `opaque`: which of them are no holes; color(i) is the colour of the i-th, with kOpaque.
    template <class Color> void put(const Brush& brush, int32_t x, uint64_t inside, uint64_t opaque, Color&& color) {
        opaque &= inside;
        if (brush.window) {
            store(window_, x, load(window_, x) | opaque);
            if (!brush.holes_raise) return;                                         // on the Game Boy Advance a hole of the object window is one like any other
            inside &= ~opaque;
            opaque = 0;
        }
        const uint64_t front = load(front_, x), in_front = lower(brush, front) & inside;
        const uint64_t nothing = (front | kMasks) - kBytes * kNothing;              // where nothing is drawn; the other bits do not matter
        const uint64_t taken = in_front & opaque;
        const uint64_t raised = brush.holes_raise ? in_front & ~opaque & ~nothing : 0;
        store(front_, x, choose(taken | raised, kBytes * brush.priority, front));
        if (holds_) {
            const uint64_t touched = taken | raised | (inside & ~opaque & nothing);
            store(last_, x, choose(touched, kBytes * (brush.priority | (brush.mosaic ? kMosaic : 0)), load(last_, x)));
        }
        for (uint64_t left = taken; left; left &= left - 1) {
            const uint32_t i = uint32_t(__builtin_ctzll(left)) >> 3;
            ObjectPixel& pixel = line_[size_t(x + int32_t(i))];
            pixel.color = color(i);
            pixel.alpha = brush.alpha;
            pixel.blended = brush.blended;
        }
    }

    // Writes what the line still lacks. `block`: the width of the mosaic, on a screen of `width` pixels.
    void finish(uint32_t block, uint32_t width);

private:
    static constexpr uint32_t kMargin = 8, kNothing = 4, kMosaic = 8;               // priorities are 0 to 3
    using Bytes = std::array<uint8_t, kMargin + kMaxWidth + kMargin>;

    static uint64_t load(const Bytes& bytes, int32_t x) {
        uint64_t eight;
        std::memcpy(&eight, bytes.data() + kMargin + x, 8);
        return eight;
    }
    static void store(Bytes& bytes, int32_t x, uint64_t eight) { std::memcpy(bytes.data() + kMargin + x, &eight, 8); }
    // Where the object's priority number is lower than that of what is drawn. No byte borrows from the next: the least is 0x80 - 4.
    static uint64_t lower(const Brush& brush, uint64_t front) { return ((front | kMasks) - kBytes * (brush.priority + 1)) & kMasks; }

    ObjectLine& line_;
    bool holds_;
    Bytes front_, last_, window_;                                                   // priority of what is drawn; priority and kMosaic of who touched it last; a mask
};

}  // namespace nue::legacy::tile2d
