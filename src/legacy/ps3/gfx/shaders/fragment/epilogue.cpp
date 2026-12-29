// What the console does with a pixel when its program is over, as far as no fixed unit of the host does it.
#include "shaders/fragment/translator.hpp"

namespace nue::legacy::ps3::rsx::shaders::fragment {
using namespace spirv;

void Translator::alpha_test(Id alpha) {
    static constexpr uint32_t kComparisons[8] = {0, OpFOrdLessThan, OpFOrdEqual, OpFOrdLessThanEqual, OpFOrdGreaterThan, OpFUnordNotEqual, OpFOrdGreaterThanEqual, 0};
    const uint32_t function = key_.alpha_test & 0xFFF, which = function - 0x200;
    if (function == 0 || which == 7) return;
    if (which > 7) fail("alpha function " + std::to_string(function));
    if (which == 0) { kill(w_.constant(OpConstantTrue, w_.t_bool(), {})); return; }
    Id reference = w_.part(resources_.uniform(Fog), 2);
    if (key_.alpha_test & kAlphaBytes) {                                  // the comparison is one of bytes, or an alpha that came out as 127.999 / 255 would not equal 128 / 255
        const auto byte = [&](Id v) { return w_.ext(GRoundEven, w_.t_float(), {w_.multiply(saturate(w_, v, 1), w_.f32(255), 1)}); };
        alpha = byte(alpha);
        reference = byte(reference);
    }
    kill(w_.pure(OpLogicalNot, w_.t_bool(), {w_.compare(kComparisons[which], alpha, reference, 1)}));
}

void Translator::clip() {
    for (uint32_t n = 0; n < 6; ++n) {
        if (!(key_.clip_planes >> n & 1)) continue;
        const Id distance = n < 3 ? w_.part(varying(kVaryingFog), 1 + n) : w_.part(varying(kVaryingClip), n - 3);
        kill(w_.compare(OpFOrdLessThan, distance, w_.f32(0), 1));
    }
}

void Translator::hand_out() {
    static constexpr uint8_t kRegisters[4] = {0, 2, 3, 4};               // or, of the half registers, h0, h4, h6, h8
    const bool full = key_.control & 0x40;
    clip();
    for (uint32_t n = 0; n < 4; ++n) {
        const bool goes_out = key_.targets >> n & 1;
        if (!goes_out && (n != 0 || !key_.alpha_test)) continue;
        Id v = registers_.read(full ? kRegisters[n] : kRegisters[n] * 2u, !full);
        if (n == 0) alpha_test(w_.part(v, 3));
        if (!goes_out) continue;
        if (key_.srgb) {
            const Id rgb = encode_srgb(w_, w_.first(v, 3));
            v = w_.join(w_.extract(w_.t_float(), rgb, 0), w_.extract(w_.t_float(), rgb, 1), w_.extract(w_.t_float(), rgb, 2), w_.part(v, 3));
        }
        const Id variable = w_.global(Output, w_.floats());
        w_.decorate(variable, {DecLocation, n});
        w_.store(variable, v);
        shader_.color_outputs |= 1u << n;
    }
    if (key_.control & 0xE) {
        const Id variable = w_.global(Output, w_.t_float());
        w_.decorate(variable, {DecBuiltIn, BiFragDepth});
        w_.store(variable, w_.part(registers_.read(1, false), 2));
        w_.execution_mode({12});                                          // DepthReplacing
        shader_.writes_depth = true;
    }
    if (!killed_) return;
    const Id drop = w_.new_id(), keep = w_.new_id();
    w_.fork(w_.pure(OpINotEqual, w_.t_bool(), {w_.load(w_.t_uint(), killed_), w_.u32(0)}), drop, keep, keep);
    w_.label(drop);
    w_.op(OpKill, {});
    w_.label(keep);
    shader_.uses_discard = true;
}

}  // namespace nue::legacy::ps3::rsx::shaders::fragment
