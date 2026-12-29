// The numbers of the pixel shader, from the registers of the raster and pixel units.
#include "nue_legacy/dol/gfx/shader.hpp"
#include "shaders/fields.hpp"
#include "shaders/note.hpp"

#include <algorithm>
#include <cstring>
#include <limits>

namespace nue::legacy::dol::gx {
using namespace shaders;

// a and c of the fog (BP 0xEE, 0xF1): 11 bits of mantissa, 8 of exponent, a sign
static float fog_number(uint32_t bp) { return State::number(bits(bp, 19, 1) << 31 | bits(bp, 11, 8) << 23 | bits(bp, 0, 11) << 12); }

void fill(const State& state, PixelUniforms& out) {
    out = {};
    const auto& bp = state.bp;
    for (uint32_t i = 0; i < 4; ++i) {
        const uint32_t red_alpha = state.tev_registers[2 * i], blue_green = state.tev_registers[2 * i + 1];
        const int32_t reg[4] = {signed_bits(red_alpha, 0, 11), signed_bits(blue_green, 12, 11), signed_bits(blue_green, 0, 11), signed_bits(red_alpha, 12, 11)};
        const uint32_t k_red_alpha = state.tev_constants[2 * i], k_blue_green = state.tev_constants[2 * i + 1];
        const uint32_t konst[4] = {bits(k_red_alpha, 0, 8), bits(k_blue_green, 12, 8), bits(k_blue_green, 0, 8), bits(k_red_alpha, 12, 8)};
        for (uint32_t c = 0; c < 4; ++c) out.registers[i][c] = reg[c], out.constants[i][c] = int32_t(konst[c]);
    }
    for (uint32_t unit = 0; unit < 8; ++unit) {
        const uint32_t image = bp[unit < 4 ? 0x88 + unit : 0xA8 + unit - 4];
        const float width = float(bits(image, 0, 10) + 1), height = float(bits(image, 10, 10) + 1);
        const float size[4] = {width, height, 1 / width, 1 / height};
        std::memcpy(out.texture_size[unit], size, sizeof size);
    }
    for (uint32_t i = 0; i < coordinate_count(bp[0x00]); ++i) {
        for (uint32_t axis = 0; axis < 2; ++axis) {
            const uint32_t scale = bp[0x30 + 2 * i + axis];
            out.coordinate_scale[i][axis] = int32_t(bits(scale, 0, 16) + 1);
            if (bits(scale, 17, 1)) note(Note::CylindricWrap, scale);
        }
    }
    for (uint32_t m = 0; m < 3; ++m) {
        const uint32_t* const column = &bp[0x06 + 3 * m];           // each has one number of either row, 10 bits after the point, and a piece of the scale
        const int32_t shift = 17 - int32_t(bits(column[0], 22, 2) | bits(column[1], 22, 2) << 2 | bits(column[2], 22, 1) << 4);
        for (uint32_t row = 0; row < 2; ++row) {
            for (uint32_t c = 0; c < 3; ++c) out.indirect_matrix[m][row][c] = signed_bits(column[c], 11 * row, 11);
            out.indirect_matrix[m][row][3] = shift;
        }
    }

    const uint32_t color = bp[0xF2];
    for (uint32_t c = 0; c < 3; ++c) out.fog_color[c] = float(bits(color, 16 - 8 * c, 8));
    out.fog[0] = fog_number(bp[0xEE]);
    out.fog[1] = float(bits(bp[0xEF], 0, 24));
    out.fog[2] = fog_number(bp[0xF1]);
    // Both without a value: games turn the fog off this way, or on everywhere, and the console decides by the signs.
    if (bits(bp[0xEE], 11, 8) == 255 && bits(bp[0xF1], 11, 8) == 255) {
        const bool everywhere = !bits(bp[0xEE], 19, 1) && !bits(bp[0xF1], 19, 1);
        out.fog[0] = 0;
        out.fog[2] = everywhere ? -std::numeric_limits<float>::infinity() : std::numeric_limits<float>::infinity();
    }
    out.fog[3] = float(int32_t(bits(bp[0xE8], 0, 10)) - 342);
    for (uint32_t i = 0; i < 12; ++i) {
        const uint32_t two = bp[0xE9 + std::min(i, 9u) / 2];
        out.fog_range[i / 4][i % 4] = float(std::min(i, 9u) & 1 ? bits(two, 0, 12) : bits(two, 12, 12)) / 64;
    }
    const float half_width = State::number(state.xf_register(0x101A));
    out.target[0] = half_width != 0 ? 1 / half_width : 0.0f;
    out.target[1] = out.target[2] = 1;

    out.alpha_reference[0] = int32_t(bits(bp[0xF3], 0, 8));
    out.alpha_reference[1] = int32_t(bits(bp[0xF3], 8, 8));
    out.alpha_reference[2] = int32_t(bits(bp[0x42], 0, 8));
    out.z_bias[0] = int32_t(bits(bp[0xF4], 0, 24));
    out.z_bias[1] = int32_t(bits(bp[0xF0], 0, 5));
}

}  // namespace nue::legacy::dol::gx
