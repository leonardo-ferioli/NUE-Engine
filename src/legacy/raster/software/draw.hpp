// One draw: its primitives in the order they are given, each pixel through the program and out to the target before the next one begins.
#pragma once

#include "geometry.hpp"
#include "output.hpp"
#include "runner.hpp"

#include <vector>

namespace nue::legacy::raster::software {

struct Attachments { Surface* color = nullptr; Surface* depth = nullptr; uint32_t width = 0, height = 0; };

class Draw {
public:
    // The viewport is filled in and suits View. `textures`: by sampler, null where there is none.
    Draw(const DrawDesc& desc, const Decoded& program, const Surface* const* textures, const Attachments& to, Runner& runner);
    // False: some index was beyond the vertices, and its primitive is not drawn.
    bool run();

private:
    enum class Read : uint8_t { fine, unusable, beyond };
    Read corner(size_t n, Corner& c) const;
    void triangle(const Corner (&corners)[3]);
    void triangle(const Spot& a, const Spot& b, const Spot& c);
    void line(Corner a, Corner b);
    void point(const Corner& c);
    // The pixels of `wanted` (bit n) of a block whose upper left one is (x, y), or the only one there. `shares`: of the second and third corner, for each pixel of the runner.
    void shade(const Between& between, int32_t x, int32_t y, unsigned wanted, const double (*shares)[2]);

    const DrawDesc& desc_;
    const Decoded& program_;
    Attachments to_;
    Runner& runner_;
    Output output_;
    View view_;
    Area area_;                                    // what may be drawn: target, viewport, scissor
    bool blocks_ = false;                          // 2 x 2 pixels at a time, for the level of detail
    bool early_;                                   // the tests come before the program, which changes nothing but time
    std::vector<Pixel> pixels_;
};

}  // namespace nue::legacy::raster::software
