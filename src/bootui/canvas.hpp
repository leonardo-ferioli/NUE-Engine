// The first-run windows: what a frame is drawn with. A frame is nothing but opaque rectangles, so the same list serves every
// renderer and the tests can read it. Sizes are given in units of the layout and land on whole device pixels.
#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace nue::bootui {

struct Quad { float x, y, w, h; uint32_t rgba; };

// Colours are 0xRRGGBBAA. mix(a, b, 0) is a, mix(a, b, 1) is b.
uint32_t mix(uint32_t a, uint32_t b, float k);

// A whole number from a whole number, the same on every machine: the windows' noise comes from here, never from the C library.
uint32_t hash32(uint32_t n);
inline float noise(uint32_t n) { return float(hash32(n) >> 8) * (1.0f / 16777216.0f); }

// A text as the letters the dot matrix has: capitals, digits and signs, a middle dot, and a box for anything else.
std::vector<uint8_t> letters(std::string_view utf8);
constexpr uint8_t kLetterSpace = 0, kLetterMissing = 64, kLetterMiddleDot = 65;

class Canvas {
public:
    Canvas(std::vector<Quad>& out, int scale, int origin_x, int origin_y) : out_(out), k_(scale), ox_(origin_x), oy_(origin_y) {}

    int scale() const { return k_; }

    // Units of the layout. The edges are rounded to device pixels; something thinner than a pixel is one pixel.
    void rect(float x, float y, float w, float h, uint32_t rgba);
    // Device pixels, as they are.
    void rect_px(float x, float y, float w, float h, uint32_t rgba);
    float px(float units) const { return units * float(k_); }

    // The title's face: every lit cell of the 5x7 matrix is a square dot, `pitch` units from the next one.
    static float dots_width(size_t count, float pitch) { return count ? float(count) * 6.0f * pitch - pitch : 0.0f; }
    // `ghost_px` device pixels to the right of every dot sits a copy in `ghost` (0 = none). `tear` gives seven sideways
    // shifts in device pixels, one per row, drawn in the ghost colour over the row it replaces (nullptr = none).
    void dots(const uint8_t* text, size_t count, float x, float y, float pitch, uint32_t rgba, uint32_t ghost, float ghost_px, const int* tear);

    // The small face: the same matrix with one unit per cell. `advance` is the distance between letters (7 is the plain one).
    static float text_width(size_t count, float advance, bool bold) { return count ? float(count - 1) * advance + (bold ? 6.0f : 5.0f) : 0.0f; }
    void text(const uint8_t* text, size_t count, float x, float y, uint32_t rgba, float advance = 7.0f, bool bold = false);

private:
    std::vector<Quad>& out_;
    int k_, ox_, oy_;
};

}  // namespace nue::bootui
