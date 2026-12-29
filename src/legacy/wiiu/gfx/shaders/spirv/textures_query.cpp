// Texture instructions that give something else: sizes, levels, differences between neighbours.
#include "shaders/spirv/translator.hpp"

namespace nue::legacy::wiiu::latte::translation {

// Width, height, depth or layers, and in w the number of levels or of samples. The level that is asked for is taken from x: AMD's manual does not say where it is, and the compiler
// of the console's games writes the same number to all four.
void Translator::size_query(const TextureFetch& t) {
    const Texture& x = texture(t.resource);
    const Id size = image_size(x, c_.as_i(coordinates(t)[0]));
    const uint32_t count = size_count(x);
    Four v{c_.u(0), c_.u(0), c_.u(0), c_.u(0)};
    for (uint32_t n = 0; n < count; ++n) v[n] = c_.i_bits(count == 1 ? size : c_.m.extract(c_.t_i, size, n));
    if (shape(x).samples) v[3] = c_.i_bits(c_.m.pure(OpImageQuerySamples, c_.t_i, {image(x)}));
    else if (t.op == tex::GET_NUMBER_OF_SAMPLES) v[3] = c_.u(1);
    else v[3] = c_.i_bits(c_.m.pure(OpImageQueryLevels, c_.t_i, {image(x)}));
    write_result(t.target, t.target_relative, t.select, v, true);
}

// The level that SAMPLE would take, inside of what the texture has and without that limit.
void Translator::level_query(const TextureFetch& t) {
    Four v{c_.u(0), c_.u(0), c_.u(0), c_.u(0)};
    if (is_pixel()) {
        const Texture& x = texture(t.resource);
        if (shape(x).samples) stop("GET_COMP_TEX_LOD of a texture with several samples");
        c_.m.capability(CapImageQuery);
        const Id at = place(t, x, numbers(coordinates(t)), false);
        const Id levels = c_.m.op_id(OpImageQueryLod, c_.vec(c_.t_f, 2), {sampled(x, t.sampler, false), at});
        for (uint32_t n = 0; n < 2; ++n) v[n] = c_.f_bits(c_.m.extract(c_.t_f, levels, n));
    }
    write_result(t.target, t.target_relative, t.select, v, false);
}

void Translator::gradients(const TextureFetch& t) {
    const Four from = numbers(coordinates(t));
    if (t.op == tex::SET_GRADIENTS_H || t.op == tex::SET_GRADIENTS_V) {
        for (uint32_t n = 0; n < 3; ++n) c_.store(gradients_[t.op == tex::SET_GRADIENTS_V][n], from[n]);
        return;
    }
    // Between the pixels of a quad. Other programs have no neighbours.
    const auto slope = [&](uint32_t op, uint32_t n) { return is_pixel() ? c_.m.op_id(op, c_.t_f, {from[n]}) : c_.f(0); };
    if (t.op == tex::KEEP_GRADIENTS) {
        for (uint32_t n = 0; n < 3; ++n) {
            c_.store(gradients_[0][n], slope(OpDPdx, n));
            c_.store(gradients_[1][n], slope(OpDPdy, n));
        }
        return;
    }
    Four v{};
    for (uint32_t n = 0; n < 4; ++n) v[n] = c_.f_bits(slope(t.op == tex::GET_GRADIENTS_H ? OpDPdx : OpDPdy, n));
    write_result(t.target, t.target_relative, t.select, v, false);
}

}  // namespace nue::legacy::wiiu::latte::translation
