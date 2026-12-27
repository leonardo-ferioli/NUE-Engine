// Pixel programs on the CPU. A program is taken apart once, when it is made (Decoded): every operand becomes four places in a file of floats, where the inputs, the constants, the immediates and the temps
// lie one after the other. A draw then goes through the operations for each pixel, or for each block of 2 x 2 pixels when a texture's level depends on the neighbours.
#pragma once

#include "nue_legacy/raster/device.hpp"
#include "sampling.hpp"

#include <vector>

namespace nue::legacy::raster::software {

// Groups of four floats in the file. The first six are the inputs of a pixel, in the order of Source.
enum Slot : unsigned { kColor0, kColor1, kTexcoord, kExtra, kPosition, kTarget, kConstants, kImmediates = kConstants + PixelProgram::kMaxConstants, kTemps = kImmediates + 256, kSlots = kTemps + PixelProgram::kMaxTemps };

struct In { uint16_t at[4] = {0, 0, 0, 0}; bool negate = false, absolute = false; };
struct Step { Op op = Op::mov; uint8_t sampler = 0; uint16_t result = 0; In a, b, c; };

struct Decoded {
    explicit Decoded(const PixelProgram& program);                   // one that PixelProgram::check() accepts
    std::vector<Step> steps;
    std::vector<Float4> immediates;
    In color, depth;
    unsigned constants = 0;
    uint8_t textures = 0;                                            // bit n: texture n is read
    uint8_t sampled = 0;                                             // bit n: with Op::sample
    uint8_t inputs = 0;                                              // bit n: slot n is read
    bool writes_depth = false, discards = false;
};

class Runner {
public:
    // Before the pixels of a draw. `textures` by sampler; null reads as zeros. `pixels` is 1, or 4 for blocks: pixel n is then at (n & 1, n >> 1) in its block.
    void start(const Decoded& program, const DrawDesc& draw, const Surface* const* textures, unsigned pixels);
    unsigned pixels() const { return pixels_; }
    float* input(unsigned pixel, Slot slot) { return files_[pixel].data() + slot * 4; }
    // `wanted`: bit n for pixel n. The others of a block are only calculated for their coordinates. Gives back the pixels that the program did not discard.
    unsigned run(unsigned wanted);
    Four color(unsigned pixel) const;
    float depth(unsigned pixel) const;

private:
    template <class F> void each(const Step& step, F f);
    void dot(const Step& step, unsigned lanes);
    void texture(const Step& step);

    const Decoded* program_ = nullptr;
    const Surface* textures_[PixelProgram::kMaxSamplers] = {};
    Sampler samplers_[PixelProgram::kMaxSamplers];
    unsigned pixels_ = 1;
    std::vector<float> files_[4];
};

}  // namespace nue::legacy::raster::software
