#include "state.hpp"

namespace nue::legacy::raster::gpu {

namespace {

uint64_t factor(BlendFactor f, bool alpha) {                   // for the alpha of a pixel a colour's factor is the alpha's: Direct3D refuses the other name
    switch (f) {
        case BlendFactor::zero: return BGFX_STATE_BLEND_ZERO;
        case BlendFactor::one: return BGFX_STATE_BLEND_ONE;
        case BlendFactor::src_color: return alpha ? BGFX_STATE_BLEND_SRC_ALPHA : BGFX_STATE_BLEND_SRC_COLOR;
        case BlendFactor::inv_src_color: return alpha ? BGFX_STATE_BLEND_INV_SRC_ALPHA : BGFX_STATE_BLEND_INV_SRC_COLOR;
        case BlendFactor::src_alpha: return BGFX_STATE_BLEND_SRC_ALPHA;
        case BlendFactor::inv_src_alpha: return BGFX_STATE_BLEND_INV_SRC_ALPHA;
        case BlendFactor::dst_alpha: return BGFX_STATE_BLEND_DST_ALPHA;
        case BlendFactor::inv_dst_alpha: return BGFX_STATE_BLEND_INV_DST_ALPHA;
        case BlendFactor::dst_color: return alpha ? BGFX_STATE_BLEND_DST_ALPHA : BGFX_STATE_BLEND_DST_COLOR;
        case BlendFactor::inv_dst_color: return alpha ? BGFX_STATE_BLEND_INV_DST_ALPHA : BGFX_STATE_BLEND_INV_DST_COLOR;
        case BlendFactor::constant: return BGFX_STATE_BLEND_FACTOR;
        case BlendFactor::inv_constant: return BGFX_STATE_BLEND_INV_FACTOR;
    }
    return BGFX_STATE_BLEND_ONE;
}

uint64_t equation(BlendOp op) {
    switch (op) {
        case BlendOp::add: return BGFX_STATE_BLEND_EQUATION_ADD;
        case BlendOp::subtract: return BGFX_STATE_BLEND_EQUATION_SUB;
        case BlendOp::reverse_subtract: return BGFX_STATE_BLEND_EQUATION_REVSUB;
        case BlendOp::min: return BGFX_STATE_BLEND_EQUATION_MIN;
        case BlendOp::max: return BGFX_STATE_BLEND_EQUATION_MAX;
    }
    return BGFX_STATE_BLEND_EQUATION_ADD;
}

uint64_t depth_test(Compare c) {
    switch (c) {
        case Compare::never: return BGFX_STATE_DEPTH_TEST_NEVER;
        case Compare::less: return BGFX_STATE_DEPTH_TEST_LESS;
        case Compare::equal: return BGFX_STATE_DEPTH_TEST_EQUAL;
        case Compare::less_equal: return BGFX_STATE_DEPTH_TEST_LEQUAL;
        case Compare::greater: return BGFX_STATE_DEPTH_TEST_GREATER;
        case Compare::not_equal: return BGFX_STATE_DEPTH_TEST_NOTEQUAL;
        case Compare::greater_equal: return BGFX_STATE_DEPTH_TEST_GEQUAL;
        case Compare::always: break;
    }
    return BGFX_STATE_DEPTH_TEST_ALWAYS;
}

uint32_t stencil_test(Compare c) {
    switch (c) {
        case Compare::never: return BGFX_STENCIL_TEST_NEVER;
        case Compare::less: return BGFX_STENCIL_TEST_LESS;
        case Compare::equal: return BGFX_STENCIL_TEST_EQUAL;
        case Compare::less_equal: return BGFX_STENCIL_TEST_LEQUAL;
        case Compare::greater: return BGFX_STENCIL_TEST_GREATER;
        case Compare::not_equal: return BGFX_STENCIL_TEST_NOTEQUAL;
        case Compare::greater_equal: return BGFX_STENCIL_TEST_GEQUAL;
        case Compare::always: break;
    }
    return BGFX_STENCIL_TEST_ALWAYS;
}

// bgfx has the same eight operations for the three cases, one behind the other.
uint32_t stencil_op(StencilOp op) {
    switch (op) {
        case StencilOp::keep: return BGFX_STENCIL_OP_FAIL_S_KEEP >> BGFX_STENCIL_OP_FAIL_S_SHIFT;
        case StencilOp::zero: return BGFX_STENCIL_OP_FAIL_S_ZERO >> BGFX_STENCIL_OP_FAIL_S_SHIFT;
        case StencilOp::replace: return BGFX_STENCIL_OP_FAIL_S_REPLACE >> BGFX_STENCIL_OP_FAIL_S_SHIFT;
        case StencilOp::increment: return BGFX_STENCIL_OP_FAIL_S_INCRSAT >> BGFX_STENCIL_OP_FAIL_S_SHIFT;
        case StencilOp::decrement: return BGFX_STENCIL_OP_FAIL_S_DECRSAT >> BGFX_STENCIL_OP_FAIL_S_SHIFT;
        case StencilOp::invert: return BGFX_STENCIL_OP_FAIL_S_INVERT >> BGFX_STENCIL_OP_FAIL_S_SHIFT;
    }
    return BGFX_STENCIL_OP_FAIL_S_KEEP >> BGFX_STENCIL_OP_FAIL_S_SHIFT;
}

uint32_t eight_bits(float v) { return !(v > 0) ? 0u : v >= 1 ? 255u : uint32_t(v * 255.0f + 0.5f); }

}  // namespace

State state_of(const DrawDesc& draw, bool color, bool depth, bool mirrored) {
    State s;
    const Blend& b = draw.blend;
    if (color) {
        if (b.write_mask & 1) s.bits |= BGFX_STATE_WRITE_R;
        if (b.write_mask & 2) s.bits |= BGFX_STATE_WRITE_G;
        if (b.write_mask & 4) s.bits |= BGFX_STATE_WRITE_B;
        if (b.write_mask & 8) s.bits |= BGFX_STATE_WRITE_A;
        if (b.enable) {
            s.bits |= BGFX_STATE_BLEND_FUNC_SEPARATE(factor(b.src, false), factor(b.dst, false), factor(b.src_alpha, true), factor(b.dst_alpha, true));
            s.bits |= BGFX_STATE_BLEND_EQUATION_SEPARATE(equation(b.op), equation(b.op_alpha));
            s.constant = eight_bits(b.constant.x) << 24 | eight_bits(b.constant.y) << 16 | eight_bits(b.constant.z) << 8 | eight_bits(b.constant.w);
        }
    }
    const Depth& d = draw.depth;
    if (depth) {
        // The renderers write a depth only while they test it: a test that always passes stands for none.
        if (d.test) s.bits |= depth_test(d.compare);
        else if (d.write) s.bits |= BGFX_STATE_DEPTH_TEST_ALWAYS;
        if (d.write) s.bits |= BGFX_STATE_WRITE_Z;
        if (d.stencil) {
            s.stencil = BGFX_STENCIL_FUNC_REF(d.stencil_reference) | BGFX_STENCIL_FUNC_RMASK(d.stencil_read_mask) | stencil_test(d.stencil_compare) | stencil_op(d.stencil_fail) << BGFX_STENCIL_OP_FAIL_S_SHIFT |
                        stencil_op(d.stencil_depth_fail) << BGFX_STENCIL_OP_FAIL_Z_SHIFT | stencil_op(d.stencil_pass) << BGFX_STENCIL_OP_PASS_Z_SHIFT;
            s.stencil_write = BGFX_STENCIL_FUNC_RMASK(d.stencil_write_mask);        // the second word is for the back of a triangle. Its operations are 0, so the first word holds for both, and its mask is what may be written
        }
    }
    switch (draw.topology) {
        case Topology::points: s.bits |= BGFX_STATE_PT_POINTS | BGFX_STATE_POINT_SIZE(1); break;
        case Topology::lines: s.bits |= BGFX_STATE_PT_LINES; break;
        case Topology::triangles:
            if (draw.cull != Cull::none) s.bits |= (draw.cull == Cull::clockwise) != mirrored ? BGFX_STATE_CULL_CW : BGFX_STATE_CULL_CCW;
            break;
    }
    return s;
}

uint32_t sampler_flags(const Sampler& sampler) {
    uint32_t flags = 0;                                        // nothing: linear, and the texture repeats
    if (sampler.min == Filter::point) flags |= BGFX_SAMPLER_MIN_POINT;
    if (sampler.mag == Filter::point) flags |= BGFX_SAMPLER_MAG_POINT;
    if (sampler.mip == Filter::point || !sampler.mips) flags |= BGFX_SAMPLER_MIP_POINT;
    if (sampler.u != Wrap::repeat) flags |= sampler.u == Wrap::mirror ? BGFX_SAMPLER_U_MIRROR : BGFX_SAMPLER_U_CLAMP;
    if (sampler.v != Wrap::repeat) flags |= sampler.v == Wrap::mirror ? BGFX_SAMPLER_V_MIRROR : BGFX_SAMPLER_V_CLAMP;
    return flags;
}

}  // namespace nue::legacy::raster::gpu
