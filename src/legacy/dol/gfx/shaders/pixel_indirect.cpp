// Texture coordinates of the TEV stages. Each one is the coordinate that the stage names, wrapped, plus what a texel of an indirect stage says, plus (on request) the
// coordinate of the stage before. All in whole numbers of 1/128 texel; what does not fit 24 bits is cut off, as the console does.
#include "shaders/pixel.hpp"

namespace nue::legacy::dol::gx::shaders {
using namespace spirv;

PixelShader::Color PixelShader::lookup(uint32_t n) {
    const Pair at = fixed(lookup_coordinate(key_.indirect_order, n));
    const uint32_t scale = key_.indirect_scale[n / 2] >> 8 * (n & 1);
    return sample(lookup_map(key_.indirect_order, n), {c_.shr(at[0], bits(scale, 0, 4)), c_.shr(at[1], bits(scale, 4, 4))});
}

// s is the texel's alpha, t its blue, u its green
constexpr uint32_t kOffsetComponent[3] = {3, 2, 1};

PixelShader::Pair PixelShader::moved(const Indirect& i, uint32_t coordinate) {
    constexpr uint32_t kUnused[4] = {0, 3, 4, 5};                   // low bits of a byte that are not part of the offset, by format
    const Color texel = lookup(i.lookup);
    Id offset[3];
    for (uint32_t axis = 0; axis < 3; ++axis) {
        const Id v = c_.shr(texel[kOffsetComponent[axis]], kUnused[i.format]);
        offset[axis] = i.bias >> axis & 1 ? c_.add(v, c_.number(i.format ? 1 : -128)) : v;
    }
    const uint32_t matrix = 2 * (i.matrix - 1);
    const Id shift = c_.whole_uniform(kIndirectMatrix, matrix, 3);
    const Id left = c_.greater(c_.number(0), shift), amount = c_.select(left, c_.sub(c_.number(0), shift), shift);                    // -14 to 17
    const Pair whole = fixed(coordinate);
    Pair out;
    for (uint32_t row = 0; row < 2; ++row) {
        Id v;
        if (i.kind == 0) {                                          // the matrix has 10 bits after the point, a coordinate 7
            v = c_.number(0);
            for (uint32_t axis = 0; axis < 3; ++axis) v = c_.add(v, c_.mul(c_.whole_uniform(kIndirectMatrix, matrix + row, axis), offset[axis]));
            v = c_.shr(v, 3);
        } else v = c_.shr(c_.mul(whole[row], offset[i.kind - 1]), 8);
        out[row] = c_.select(left, c_.shl_by(v, amount), c_.shr_by(v, amount));
    }
    return out;
}

Id PixelShader::wrapped(Id v, uint32_t mode) {
    if (mode == 0) return v;
    if (mode > 5) return c_.number(0);
    return c_.band(v, (256 << 7 >> (mode - 1)) - 1);
}

// The bits of a component that are not part of the offset, moved to the top; five of them count.
Id PixelShader::bump(const Indirect& i) {
    constexpr uint32_t kUp[4] = {0, 5, 4, 3};
    return c_.is_byte(c_.band(c_.shl(lookup(i.lookup)[kOffsetComponent[i.bump - 1]], kUp[i.format]), 0xF8));
}

void PixelShader::coordinates() {
    const uint32_t stages = stage_count(key_.general);
    bool needed[17] = {};
    for (uint32_t n = stages; n-- > 0;) needed[n] = stage_order(key_.order, n).enable || (n + 1 < stages && needed[n + 1] && stage_indirect(key_.indirect[n + 1]).add_previous);
    for (uint32_t n = 0; n < stages; ++n) {
        if (!needed[n]) continue;
        const Indirect i = stage_indirect(key_.indirect[n]);
        const uint32_t coordinate = stage_order(key_.order, n).coordinate;
        const Pair from = fixed(coordinate), offset = i.moves() ? moved(i, coordinate) : Pair{c_.number(0), c_.number(0)};
        for (uint32_t axis = 0; axis < 2; ++axis) {
            Id v = c_.add(wrapped(from[axis], axis ? i.wrap_t : i.wrap_s), offset[axis]);
            if (i.add_previous && n) v = c_.add(at_[n - 1][axis], v);
            at_[n][axis] = c_.shr(c_.shl(v, 8), 8);
        }
    }
}

}  // namespace nue::legacy::dol::gx::shaders
