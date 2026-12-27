#include "output.hpp"

#pragma STDC FP_CONTRACT OFF

namespace nue::legacy::raster::software {

bool compare(Compare how, uint32_t incoming, uint32_t kept) {
    switch (how) {
        case Compare::never: return false;
        case Compare::less: return incoming < kept;
        case Compare::equal: return incoming == kept;
        case Compare::less_equal: return incoming <= kept;
        case Compare::greater: return incoming > kept;
        case Compare::not_equal: return incoming != kept;
        case Compare::greater_equal: return incoming >= kept;
        case Compare::always: break;
    }
    return true;
}

uint8_t stencil_result(StencilOp op, uint8_t kept, uint8_t reference) {
    switch (op) {
        case StencilOp::keep: break;
        case StencilOp::zero: return 0;
        case StencilOp::replace: return reference;
        case StencilOp::increment: return kept == 255 ? uint8_t(255) : uint8_t(kept + 1);
        case StencilOp::decrement: return kept == 0 ? uint8_t(0) : uint8_t(kept - 1);
        case StencilOp::invert: return uint8_t(~kept);
    }
    return kept;
}

float blend_factor(BlendFactor factor, unsigned channel, const Four& source, const Four& kept, const Four& constant) {
    switch (factor) {
        case BlendFactor::zero: return 0;
        case BlendFactor::one: return 1;
        case BlendFactor::src_color: return source[channel];
        case BlendFactor::inv_src_color: return 1 - source[channel];
        case BlendFactor::src_alpha: return source[3];
        case BlendFactor::inv_src_alpha: return 1 - source[3];
        case BlendFactor::dst_alpha: return kept[3];
        case BlendFactor::inv_dst_alpha: return 1 - kept[3];
        case BlendFactor::dst_color: return kept[channel];
        case BlendFactor::inv_dst_color: return 1 - kept[channel];
        case BlendFactor::constant: return constant[channel];
        case BlendFactor::inv_constant: return 1 - constant[channel];
    }
    return 0;
}

float blend_channel(BlendOp op, float source, float source_factor, float kept, float kept_factor) {
    if (op == BlendOp::min) return source < kept ? source : kept;                  // these two know no factors
    if (op == BlendOp::max) return source > kept ? source : kept;
    const float s = source * source_factor, k = kept * kept_factor;
    return op == BlendOp::subtract ? s - k : op == BlendOp::reverse_subtract ? k - s : s + k;
}

Output::Output(Surface* color, Surface* depth, const Blend& blend, const Depth& state)
    : color_(color), depth_(depth), blend_(blend), state_(state), constant_{blend.constant.x, blend.constant.y, blend.constant.z, blend.constant.w}, limited_(!color || holds_only_0_to_1(color->desc.format)) {
    if (limited_) for (float& c : constant_) c = cut(c);
}

bool Output::passes(uint32_t x, uint32_t y, float z) {
    if (!depth_ || !(state_.test || state_.write || state_.stencil)) return true;
    const uint32_t word = depth_->depth_word(x, y), kept = word & kDepthTop, incoming = to_steps(z, kDepthTop);
    const uint8_t stencil = uint8_t(word >> 24);
    const bool stencil_ok = !state_.stencil || compare(state_.stencil_compare, uint32_t(state_.stencil_reference & state_.stencil_read_mask), uint32_t(stencil & state_.stencil_read_mask));
    const bool depth_ok = !state_.test || compare(state_.compare, incoming, kept);
    uint32_t stencil_now = stencil;
    if (state_.stencil) {
        const uint8_t result = stencil_result(!stencil_ok ? state_.stencil_fail : !depth_ok ? state_.stencil_depth_fail : state_.stencil_pass, stencil, state_.stencil_reference);
        stencil_now = uint32_t((stencil & ~state_.stencil_write_mask) | (result & state_.stencil_write_mask)) & 0xFFu;
    }
    const bool drawn = stencil_ok && depth_ok;
    const uint32_t now = (drawn && state_.write ? incoming : kept) | stencil_now << 24;
    if (now != word) depth_->set_depth_word(x, y, now);
    return drawn;
}

void Output::write(uint32_t x, uint32_t y, Four color) {
    if (!color_ || !(blend_.write_mask & 0xF)) return;
    if (limited_) for (float& c : color) c = cut(c);
    if (blend_.enable) {
        const Four kept = color_->load(0, x, y), source = color;
        for (unsigned c = 0; c < 4; ++c) {
            const bool alpha = c == 3;
            color[c] = blend_channel(alpha ? blend_.op_alpha : blend_.op, source[c], blend_factor(alpha ? blend_.src_alpha : blend_.src, c, source, kept, constant_), kept[c],
                                     blend_factor(alpha ? blend_.dst_alpha : blend_.dst, c, source, kept, constant_));
        }
    }
    color_->store(x, y, color, blend_.write_mask);
}

}  // namespace nue::legacy::raster::software
