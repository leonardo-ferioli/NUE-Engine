// The stages of TEV: target = (d + bias + mix(a, b, c)) * scale for colour and alpha apart, in whole numbers. a, b and c are cut to 8 bits, d keeps the 11 with sign of a
// register. Both halves of a stage read the registers as they were before it.
#include "shaders/pixel.hpp"

namespace nue::legacy::dol::gx::shaders {
using namespace spirv;

Id PixelShader::konst(uint32_t selection, uint32_t component) {
    constexpr int32_t kFractions[8] = {255, 223, 191, 159, 128, 96, 64, 32};                         // 1, 7/8, ... 1/8
    if (selection < 8) return c_.number(kFractions[selection]);
    if (selection >= 16) component = (selection - 16) / 4;          // one component of a constant for all
    else if (selection < 12 || component == 3) return c_.number(0); // no such constant; an alpha cannot name a whole one
    return c_.is_byte(c_.whole_uniform(kConstants, selection % 4, component));
}

PixelShader::Color PixelShader::stage_raster(uint32_t n) {
    const Order order = stage_order(key_.order, n);
    Color from;
    if (order.channel < 2) from = raster(order.channel);
    else if (order.channel == kBump || order.channel == kBumpWide) {
        const Indirect i = stage_indirect(key_.indirect[n]);
        Id v = i.bump ? bump(i) : c_.number(0);
        if (order.channel == kBumpWide) v = c_.is_byte(c_.add(v, c_.shr(v, 5)));                     // the low three bits are 0: 248 becomes 255
        from = {v, v, v, v};
    } else from.fill(c_.number(0));
    const auto swap = swap_table(key_.konst, bits(key_.alpha[n], 0, 2));
    return {from[swap[0]], from[swap[1]], from[swap[2]], from[swap[3]]};
}

PixelShader::Color PixelShader::stage_texel(uint32_t n) {
    Color from;
    if (stage_order(key_.order, n).enable) from = last_texel_;
    else from.fill(c_.number(coordinate_count(key_.general) ? 255 : 0));                            // a stage without a texture sees white; a draw without coordinates black
    const auto swap = swap_table(key_.konst, bits(key_.alpha[n], 2, 2));
    return {from[swap[0]], from[swap[1]], from[swap[2]], from[swap[3]]};
}

Id PixelShader::limited(const Combiner& k, Id v) { return k.clamp ? c_.clamp(v, 0, 255) : c_.clamp(v, -1024, 1023); }

// a and b mixed by c, where 255 counts as 1: c is stretched to 256 steps. The scale is applied before the last eight bits go, and what is subtracted rounds halves down.
Id PixelShader::mixed(const Combiner& k, Id a, Id b, Id c, Id d) {
    const uint32_t doubled = k.scale == 1 ? 1 : k.scale == 2 ? 2 : 0;
    const Id weight = c_.add(c, c_.shr(c, 7));
    Id mix;
    if (c_.known(weight) == 0) mix = c_.shl(a, doubled);            // the bits below the point are 0, there is nothing to round
    else if (c_.known(weight) == 256) mix = c_.shl(b, doubled);
    else {
        mix = c_.shl(c_.add(c_.shl(a, 8), c_.mul(c_.sub(b, a), weight)), doubled);
        if (k.scale != 3) mix = c_.add(mix, c_.number(k.op ? 127 : 128));
        mix = c_.shr(mix, 8);
    }
    const Id base = c_.shl(c_.add(d, c_.number(k.bias == 1 ? 128 : k.bias == 2 ? -128 : 0)), doubled);
    const Id sum = k.op ? c_.sub(base, mix) : c_.add(base, mix);
    return limited(k, k.scale == 3 ? c_.shr(sum, 1) : sum);
}

Id PixelShader::compared(const Combiner& k, Id condition, Id c, Id d) { return limited(k, c_.add(d, c_.select(condition, c, c_.number(0)))); }

void PixelShader::stage(uint32_t n) {
    const Combiner color = color_combiner(key_.color[n]), alpha = alpha_combiner(key_.alpha[n]);
    const StageReads reads = stage_reads(key_.color[n], key_.alpha[n]);
    const Order order = stage_order(key_.order, n);
    if (order.enable) {
        const bool plain = stage_indirect(key_.indirect[n]).plain_lod != 0;
        const Pair before = plain ? texels(order.coordinate) : Pair{};
        last_texel_ = sample(order.map, at_[n], plain ? &before : nullptr);
    }
    const Color raster_color = reads.raster ? stage_raster(n) : Color{}, texel = reads.texel ? stage_texel(n) : Color{};
    const uint32_t color_konst_at = color_konst(key_.konst, n), alpha_konst_at = alpha_konst(key_.konst, n);

    const auto color_argument = [&](uint32_t what, uint32_t channel) -> Id {
        if (what < 8) return registers_[what / 2][what & 1 ? 3 : channel];                           // the previous result, then the registers 0 to 2: colour, alpha
        switch (what) {
            case kTexelColor: return texel[channel];
            case kTexelAlpha: return texel[3];
            case kRasterColor: return raster_color[channel];
            case kRasterAlpha: return raster_color[3];
            case kOne: return c_.number(255);
            case kHalf: return c_.number(128);
            case kKonst: return konst(color_konst_at, channel);
            default: return c_.number(0);
        }
    };
    const auto alpha_argument = [&](uint32_t what) -> Id {
        if (what < 4) return registers_[what][3];
        return what == kAlphaTexel ? texel[3] : what == kAlphaRaster ? raster_color[3] : what == kAlphaKonst ? konst(alpha_konst_at, 3) : c_.number(0);
    };

    // Comparisons look at the red, at green and red as one number, or at all three with blue on top. The alpha half does so too, with the colour half's a and b.
    const auto as_number = [&](uint32_t what, uint32_t channels) {
        Id v = c_.byte(color_argument(what, 0));
        for (uint32_t c = 1; c < channels; ++c) v = c_.add(v, c_.shl(c_.byte(color_argument(what, c)), 8 * c));
        return v;
    };
    const auto condition = [&](const Combiner& k, Id a, Id b) { return k.op ? c_.equal(a, b) : c_.greater(a, b); };
    const auto wide_condition = [&](const Combiner& k) { return condition(k, as_number(color.a, k.scale + 1), as_number(color.b, k.scale + 1)); };

    Color out;
    for (uint32_t i = 0; i < 3; ++i) {
        const Id a = c_.byte(color_argument(color.a, i)), b = c_.byte(color_argument(color.b, i)), c = c_.byte(color_argument(color.c, i)), d = color_argument(color.d, i);
        out[i] = !color.compares() ? mixed(color, a, b, c, d) : compared(color, color.scale == 3 ? condition(color, a, b) : wide_condition(color), c, d);
    }
    const Id a = c_.byte(alpha_argument(alpha.a)), b = c_.byte(alpha_argument(alpha.b)), c = c_.byte(alpha_argument(alpha.c)), d = alpha_argument(alpha.d);
    out[3] = !alpha.compares() ? mixed(alpha, a, b, c, d) : compared(alpha, alpha.scale == 3 ? condition(alpha, a, b) : wide_condition(alpha), c, d);

    for (uint32_t i = 0; i < 3; ++i) registers_[color.target][i] = out[i];
    registers_[alpha.target][3] = out[3];
}

}  // namespace nue::legacy::dol::gx::shaders
