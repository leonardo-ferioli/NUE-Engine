// The end of a pixel's way: stencil and depth, blending, writing.
#pragma once

#include "surface.hpp"

namespace nue::legacy::raster::software {

bool compare(Compare how, uint32_t incoming, uint32_t kept);          // less: incoming < kept
uint8_t stencil_result(StencilOp op, uint8_t kept, uint8_t reference);
float blend_channel(BlendOp op, float source, float source_factor, float kept, float kept_factor);
// Of channel `channel` (3: alpha, where the colour factors are the alpha ones).
float blend_factor(BlendFactor factor, unsigned channel, const Four& source, const Four& kept, const Four& constant);

class Output {
public:
    Output(Surface* color, Surface* depth, const Blend& blend, const Depth& state);
    // Stencil and depth test of a pixel, with everything that they write. True: the colour is drawn.
    bool passes(uint32_t x, uint32_t y, float z);
    void write(uint32_t x, uint32_t y, Four color);

private:
    Surface* color_;
    Surface* depth_;
    const Blend& blend_;
    const Depth& state_;
    Four constant_;
    bool limited_;                                                    // the target holds 0 to 1: source, factors and result are cut to that
};

}  // namespace nue::legacy::raster::software
