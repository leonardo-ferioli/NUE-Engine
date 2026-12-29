// What follows the last stage: the alpha test, the depth (of the triangle, or of a texture), dither, fog, and the colour in the bits that the frame buffer keeps.
#include "shaders/pixel.hpp"

namespace nue::legacy::dol::gx::shaders {
using namespace spirv;

bool PixelShader::alpha_test(Id alpha) {
    Module& m = c_.m;
    if (key_.alpha_test == kPasses) return true;
    out_.uses_discard = true;
    if (key_.alpha_test == kFails) {
        m.op(OpKill, {});
        return false;
    }
    const AlphaTest t = shaders::alpha_test(key_.alpha_test);
    const auto holds = [&](uint32_t function, uint32_t reference) {
        const Id r = c_.whole_uniform(kAlphaReference, 0, reference);
        switch (function) {
            case kNever: return c_.truth(false);
            case 1: return c_.greater(r, alpha);
            case 2: return c_.equal(alpha, r);
            case 3: return c_.negated(c_.greater(alpha, r));
            case 4: return c_.greater(alpha, r);
            case 5: return c_.negated(c_.equal(alpha, r));
            case 6: return c_.negated(c_.greater(r, alpha));
            default: return c_.truth(true);
        }
    };
    const Id first = holds(t.first, 0), second = holds(t.second, 1);
    Id passes;
    if (t.logic == 0) passes = t.first == kAlways ? second : t.second == kAlways ? first : c_.both(first, second);
    else passes = t.logic == 1 ? c_.either(first, second) : t.logic == 2 ? c_.differ(first, second) : c_.negated(c_.differ(first, second));
    const Id gone = m.new_id(), on = m.new_id();
    m.op(OpSelectionMerge, {on, 0});
    m.op(OpBranchConditional, {passes, on, gone});
    m.op(OpLabel, {gone});
    m.op(OpKill, {});
    m.op(OpLabel, {on});
    return true;
}

Id PixelShader::depth() {
    const uint32_t type = bits(key_.z_texture, 0, 2), operation = bits(key_.z_texture, 2, 2);         // type: 0 8 bits, 1 16 bits, 2 24 bits; operation: 1 add, 2 replace
    const auto of_triangle = [&] { return c_.to_whole(c_.fclamp(c_.fmul(place(2), c_.real(16777216.0f)), 0, 16777215.0f)); };
    if (!operation) return of_triangle();
    Color t = last_texel_;
    if (!t[0]) t.fill(c_.number(0));                                // no stage has read a texture
    Id v = type == 0 ? t[3] : type == 1 ? c_.add(t[0], c_.shl(t[3], 8)) : c_.add(t[2], c_.add(c_.shl(t[1], 8), c_.shl(t[0], 16)));
    v = c_.add(v, c_.whole_uniform(kZBias, 0, 0));
    if (operation == 1) v = c_.add(v, of_triangle());
    return c_.band(v, 0xFFFFFF);
}

// Fog is a function of the distance along the view; towards the sides of the picture the way to a point is longer than that. A table, by the distance from the middle.
Id PixelShader::range_adjusted(Id distance) {
    const Id off = c_.fmul(c_.fsub(console_place(0), c_.real_uniform(kFog, 0, 3)), c_.real_uniform(kTarget, 0, 0));                   // -1 to 1 across the viewport
    const Id at = c_.fclamp(c_.fsub(c_.real(9), c_.fmul(c_.ext(GFAbs, c_.t_real(), {off}), c_.real(9))), 0, 9), below = c_.to_whole(at);
    const auto entry = [&](Id index) {
        const Id four = c_.uniform_at(kFogRange, c_.shr(index, 2));
        return c_.m.pure(OpVectorExtractDynamic, c_.t_real(), {four, c_.band(index, 3)});
    };
    const Id low = entry(below), high = entry(c_.add(below, c_.number(1)));
    Id k = c_.fadd(low, c_.fmul(c_.fsub(high, low), c_.fsub(at, c_.to_real(below))));
    k = c_.fmax(k, c_.real(1.0f / 65536.0f));                       // a table that nobody filled
    const Id way = c_.ext(GSqrt, c_.t_real(), {c_.fadd(c_.fmul(off, off), c_.fmul(k, k))});
    return c_.fmul(distance, c_.fdiv(way, k));
}

Id PixelShader::fog(Id depth) {
    const auto parameter = [&](uint32_t i) { return c_.real_uniform(kFog, 0, i); };
    Id distance;
    if (fog_orthographic(key_.fog)) distance = c_.fdiv(c_.fmul(parameter(0), c_.to_real(depth)), c_.real(16777216.0f));
    else {
        const Id below = c_.sub(c_.to_whole(parameter(1)), c_.shr_by(depth, c_.whole_uniform(kZBias, 0, 1)));
        distance = c_.fdiv(c_.fmul(parameter(0), c_.real(16777216.0f)), c_.to_real(c_.select(c_.equal(below, c_.number(0)), c_.number(1), below)));
    }
    if (key_.fog & kFogAdjusted) distance = range_adjusted(distance);
    Id amount = c_.fclamp(c_.fsub(distance, parameter(2)), 0, 1);
    const uint32_t type = fog_type(key_.fog);
    if (type >= 4) {                                                // 4 and 5: 1 - 2^-8x, with x or its square; 6 and 7: 2^-8(1-x)
        const Id x = type >= 6 ? c_.fsub(c_.real(1), amount) : amount, power = type & 1 ? c_.fmul(x, x) : x;
        amount = c_.ext(GExp2, c_.t_real(), {c_.fmul(c_.real(-8), power)});
        if (type < 6) amount = c_.fsub(c_.real(1), amount);
    }
    return c_.rounded(c_.fmul(amount, c_.real(256)));
}

void PixelShader::end() {
    Module& m = c_.m;
    const bool two = key_.destination_alpha == 2;
    const Id written = c_.output(0, c_.t_real(4)), blended = two ? c_.second_output(0, c_.t_real(4)) : 0;
    if (two) m.decorate(written, {DecIndex, 0});
    out_.color_outputs = 1;

    // The last stage's results leave, whichever register it wrote
    const uint32_t last = stage_count(key_.general) - 1;
    const Color& color = registers_[color_combiner(key_.color[last]).target];
    Id rgb[3], alpha = c_.byte(registers_[alpha_combiner(key_.alpha[last]).target][3]);
    for (uint32_t i = 0; i < 3; ++i) rgb[i] = c_.byte(color[i]);
    if (!alpha_test(alpha)) return;
    // An alpha of 1 passes the test and yet blends as 0: found on the console, and pictures depend on it
    alpha = c_.is_byte(c_.select(c_.equal(alpha, c_.number(1)), c_.number(0), alpha));

    const bool with_fog = fog_type(key_.fog) != 0;
    const Id z = key_.z_texture || with_fog ? depth() : 0;
    if (key_.z_texture & kZWritten) {
        m.execution_mode({12});                                     // DepthReplacing
        m.op(OpStore, {c_.builtin_output(BiFragDepth, c_.t_real()), c_.fmul(c_.to_real(z), c_.real(1.0f / 16777216.0f))});
        out_.writes_depth = true;
    }

    if (key_.pixel_format & kDithered) {                            // 2 x 2 pixels: 0, 1, 2, 3 on what the six bits lose. 255 stays white
        const Id x = c_.band(c_.to_whole(console_place(0)), 1), y = c_.band(c_.to_whole(console_place(1)), 1);
        const Id step = c_.add(c_.shl(c_.bxor(x, y), 1), y);
        for (Id& v : rgb) v = c_.is_byte(c_.add(c_.sub(v, c_.shr(v, 6)), step));
    }
    if (with_fog) {
        const Id amount = fog(z), rest = c_.sub(c_.number(256), amount);
        for (uint32_t i = 0; i < 3; ++i)
            rgb[i] = c_.is_byte(c_.shr(c_.add(c_.mul(rgb[i], rest), c_.mul(c_.to_whole(c_.real_uniform(kFogColor, 0, i)), amount)), 8));
    }

    const bool six = key_.pixel_format & kSixBits;
    const auto kept = [&](Id v) { return six ? c_.fdiv(c_.to_real(c_.shr(v, 2)), c_.real(63)) : c_.fdiv(c_.to_real(v), c_.real(255)); };
    const Id constant_alpha = key_.destination_alpha ? c_.is_byte(c_.whole_uniform(kAlphaReference, 0, 2)) : alpha;
    m.op(OpStore, {written, c_.vector({kept(rgb[0]), kept(rgb[1]), kept(rgb[2]), kept(constant_alpha)})});
    if (two) m.op(OpStore, {blended, c_.vector({c_.real(0), c_.real(0), c_.real(0), c_.fdiv(c_.to_real(alpha), c_.real(255))})});
    m.op(OpReturn, {});
}

}  // namespace nue::legacy::dol::gx::shaders
