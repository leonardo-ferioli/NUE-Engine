// Shows the finished pictures of a handheld on NUE's screen: one or two, in an arrangement, at a whole or any scale, with the colours of the panel if asked. The
// pictures come from Game Boy Advance, Nintendo DS and the frame buffers that a Nintendo 3DS program writes itself.
//
// Level B is the renderer interface of Direct3D 11.X (nue_legacy/d3d11x/gpu.hpp): its null adapter hashes what is shown, its bgfx adapter draws.
#pragma once
#include "nue_legacy/d3d11x/gpu.hpp"

#include <memory>
#include <span>

namespace nue::legacy::lcd {

enum class Pixels : uint8_t { Bgr555, Rgb565, Rgba8, Bgr888 };                              // Bgr555: 16 bits, red in the lowest five (Game Boy Advance, Nintendo DS)
uint32_t bytes_per_pixel(Pixels p);

struct Picture {
    std::span<const uint8_t> bytes;
    uint32_t width = 0, height = 0, pitch = 0;                                              // pitch: bytes from one row to the next
    Pixels pixels = Pixels::Bgr555;
};
enum class Arrangement : uint8_t { Stacked, SideBySide, LargeAndSmall, OnlyFirst, OnlySecond };
enum class Colors : uint8_t { Raw, Panel };                                                 // Panel: the washed-out look that games were drawn for. Never part of what tests hash

struct Layout {
    Arrangement arrangement = Arrangement::Stacked;
    uint32_t gap = 0;                                                                       // rows of the first picture's size between two stacked ones
    bool whole_scale = true;
    Colors colors = Colors::Raw;
};
struct Area { float x = 0, y = 0, width = 0, height = 0; };                                 // in pixels of the output
struct Placed { Area first, second; uint32_t width = 0, height = 0; };                      // width, height: of the composed picture
// Where the pictures are when the output has this size. For drawing, and for a touch on the second one.
Placed place(const Layout& layout, uint32_t first_width, uint32_t first_height, uint32_t second_width, uint32_t second_height, uint32_t output_width, uint32_t output_height);
bool to_picture(const Area& area, uint32_t width, uint32_t height, float x, float y, uint32_t& px, uint32_t& py);      // an output pixel in the picture's own pixels; false: outside

void convert(const Picture& from, Colors colors, std::span<uint32_t> rgba8);                // width * height pixels

class Screen {
public:
    static std::unique_ptr<Screen> create(d3d11x::Gpu& gpu);
    virtual ~Screen() = default;
    // One frame: `second` may be null. The composed picture is as large as the layout needs at scale 1; the renderer's window stretches it.
    virtual void show(const Picture& first, const Picture* second, const Layout& layout) = 0;
};

}  // namespace nue::legacy::lcd
