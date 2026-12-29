#include "vertex/finish.hpp"

#include "vertex/arithmetic.hpp"
#include "vertex/layout.hpp"

namespace nue::legacy::xbox::gfx::vtx {
namespace {

// The rasteriser works in 1/16 pixel and drops what lies between. Then from pixels to -1..1 with y up; the renderer divides by w again.
Val clip_position(Code& c, const Results& r) {
    const Val target = c.row(kRowTarget), w = divisor(r.position[3]);
    const Val pixel = cut(pick(r.position, {0, 1}) * 16.0f) * 0.0625f;
    const Val x = pixel[0] * target[0] - 1.0f, y = c.number(1) - pixel[1] * target[1], z = r.position[2] * target[2];
    return join({x * w, y * w, r.depth_divided ? z * w : z, w});
}

// 0 to 1, and 1 for what is not a number.
Val color(Val v) { return greatest(least(v, v.code->number(1, v.size)), v.code->number(0, v.size)); }

// How much of the fragment's own colour is left. With `at` = bias + distance * multiplier - 1.5 the exponential modes are 2^(16 at) and 2^(-32 at^2): Direct3D's bias of 1.5
// makes `at` the scaled distance. An infinite distance does not go through the formula: it has a result of its own for each mode, unless the multiplier is 0.
Val fog_factor(Code& c, Fog mode, Val distance) {
    const Val parameters = c.row(kRowFog), bias = parameters[0], multiplier = parameters[1];
    const bool linear = mode == Fog::Linear || mode == Fog::LinearAbsolute;
    const Val scaled = times(distance, multiplier), beyond = c.number(linear || mode == Fog::Exp ? 1.0f : 0.0f);
    const Val at = bias + scaled - (linear ? 1.0f : 1.5f);
    Val factor;
    switch (mode) {
        case Fog::Linear: factor = at; break;
        case Fog::LinearAbsolute: factor = absolute(at); break;
        case Fog::Exp: factor = power_of_two(at * 16.0f); break;
        case Fog::ExpAbsolute: factor = power_of_two(absolute(at) * -16.0f); break;
        default: factor = power_of_two(at * at * -32.0f); break;
    }
    const Cond infinite = linear ? is_infinite(distance) : is_infinite(distance) & !(multiplier == 0.0f), outside = is_nan(distance) | infinite;
    const Val limit = c.bits(0x7F7FFFFF);
    return greatest(least(select(outside, beyond, factor), limit), -limit);
}

}  // namespace

Val divisor(Val w) {
    Code& c = *w.code;
    const Val size = least(greatest(absolute(w), c.number(0x1p-64f)), c.number(0x1p64f));
    return select(w > -1.17549435e-38f, size, -size);
}

void finish(Code& c, const Flags& flags, const Results& r) {
    c.position(clip_position(c, r));
    c.point_size(r.point_size);

    // Without specular there is a black one. Its alpha is the chip's own 1 unless a setting lets the material's or the program's through.
    const Val black = c.numbers(0, 0, 0, 1);
    const auto second = [&](Val v) { return !flags.specular ? black : flags.specular_alpha ? color(v) : color(join({v[0], v[1], v[2], c.number(1)})); };
    c.output(0, color(r.diffuse));
    c.output(1, second(r.specular));
    c.output(2, color(r.back_diffuse));
    c.output(3, second(r.back_specular));

    // y is the distance itself, for a fragment shader that wants to compute the factor per pixel as the chip does.
    const Val none = c.number(0);
    c.output(4, flags.fog == Fog::Off ? c.numbers(1, 0, 0, 1) : join({fog_factor(c, flags.fog, r.fog_distance), r.fog_distance, none, c.number(1)}));
    for (uint32_t stage = 0; stage < 4; ++stage) c.output(5 + stage, r.texture[stage]);
}

}  // namespace nue::legacy::xbox::gfx::vtx
