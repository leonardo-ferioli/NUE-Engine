// The end of a pixel: thrown away or not, colours in the targets that they belong to, depth.
#include "shaders/spirv/translator.hpp"

namespace nue::legacy::wiiu::latte::translation {

// SX_ALPHA_TEST_CONTROL: the alpha of the first colour against SX_ALPHA_REF.
void Translator::alpha_test() {
    const uint32_t control = key_.alpha_test, how = control & 7;
    const bool on = (control >> 3 & 1) && !(control >> 8 & 1);
    const auto it = colors_.find(0);
    if (!on || how == 7 || it == colors_.end()) return;
    if (how == 0) { kill(c_.truth(true)); return; }
    static constexpr uint32_t kPasses[7] = {0, OpFOrdLessThan, OpFOrdEqual, OpFOrdLessThanEqual, OpFOrdGreaterThan, OpFUnordNotEqual, OpFOrdGreaterThanEqual};
    kill(c_.not_b(c_.op_b(kPasses[how], c_.as_f(c_.load(it->second[3])), c_.as_f(layer(2)))));
}

// The first export goes to the first target that CB_SHADER_MASK has components of, the second to the second. With MULTIWRITE_ENABLE the first one goes to all of them.
void Translator::write_colors() {
    Module& m = c_.m;
    const bool everywhere = key_.color_control >> 1 & 1;
    uint32_t export_number = 0;
    for (uint32_t target = 0; target < 8; ++target) {
        const uint32_t mask = key_.output_control >> (target * 4) & 15;
        if (!mask) continue;
        const auto it = colors_.find(everywhere ? 0 : export_number++);
        if (it == colors_.end()) continue;
        const uint32_t number = key_.targets[target];
        const Id scalar = number == 0 ? c_.t_f : number == 1 ? c_.t_u : c_.t_i, type = c_.vec(scalar, 4), variable = m.global(Output, type);
        m.decorate(variable, {DecLocation, target});
        Module::Words parts;
        for (uint32_t n = 0; n < 4; ++n) {
            const Id bits = mask >> n & 1 ? c_.load(it->second[n]) : c_.u(n < 3 ? 0 : number ? 1 : 0x3F800000);
            parts.push_back(number == 0 ? c_.as_f(bits) : number == 1 ? bits : c_.as_i(bits));
        }
        m.op(OpStore, {variable, m.construct(type, parts)});
        out_.shader.color_outputs |= 1u << target;
    }
}

// Export 61: depth, stencil and samples in x, y and z, each when DB_SHADER_CONTROL says so.
void Translator::write_depth() {
    if (!exports_depth_) return;
    Module& m = c_.m;
    const uint32_t control = key_.export_control;
    if (control >> 1 & 1) stop("the program writes the stencil (STENCIL_REF_EXPORT)");
    if (control & 1) {
        m.execution_mode({12});                            // DepthReplacing
        m.op(OpStore, {builtin(Output, BiFragDepth, c_.t_f), c_.as_f(c_.load(depth_export_[0]))});
        out_.shader.writes_depth = true;
    }
    if (control >> 8 & 1) {                                // MASK_EXPORT
        const Id samples = builtin(Output, BiSampleMask, m.t_array(c_.t_i, 1));
        m.op(OpStore, {m.pure(OpAccessChain, m.t_ptr(Output, c_.t_i), {samples, c_.u(0)}), c_.as_i(c_.load(depth_export_[2]))});
    }
}

void Translator::pixel_end() {
    alpha_test();
    if (kills_) {
        const Code::If gone = c_.begin_if(c_.load(killed_));
        c_.kill_pixel();
        c_.end_if(gone);
        out_.shader.uses_discard = true;
    }
    write_colors();
    write_depth();
    c_.end_program();
}

}  // namespace nue::legacy::wiiu::latte::translation
