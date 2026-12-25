// Inputs, outputs and system values. Locations are Direct3D register numbers, always whole vec4s, so any pair of stages that links in Direct3D links here.
#include "spirv/translator.hpp"

namespace nue::d3d11x {
using namespace spv;
using dxbc::ShaderKind;
using dxbc::SystemValue;

const dxbc::SignatureElement* Translator::element(const std::vector<dxbc::SignatureElement>& sig, uint32_t reg, uint32_t mask) const {
    for (const dxbc::SignatureElement& e : sig) if (e.reg == reg && (e.mask & mask)) return &e;
    return nullptr;
}

uint32_t Translator::input_vertices() const {
    switch (gs_input_primitive_) { case 1: return 1; case 2: return 2; case 3: return 3; case 6: return 4; case 7: return 6; default: fail("geometry shader input primitive"); }
}

static Num component_number(const dxbc::SignatureElement* e) { return !e || e->component_type == 3 || e->component_type == 0 ? Num::F : e->component_type == 1 ? Num::U : Num::I; }

void Translator::declare_input(const In& in) {
    const Operand& o = in.operands.at(0);
    if (o.type != OT::Input) return;   // primitive id, thread ids, coverage: created when they are read
    const uint32_t reg = o.index.back().offset;
    const bool special = in.op == Op::dcl_input_sgv || in.op == Op::dcl_input_siv || in.op == Op::dcl_input_ps_sgv || in.op == Op::dcl_input_ps_siv;
    if (s_.kind == ShaderKind::Geometry) {
        if (gs_inputs_.contains(reg)) return;
        const Id var = m_.global(Input, m_.t_array(vec(Num::F, 4), input_vertices()));
        if (!special) m_.decorate(var, {DecLocation, reg});
        else if (SystemValue(in.extra.at(0)) == SystemValue::Position) m_.decorate(var, {DecBuiltIn, BiPosition});
        else fail("geometry shader system value " + std::to_string(in.extra[0]));
        gs_inputs_[reg] = var;
        return;
    }
    if (!inputs_.contains(reg)) inputs_[reg] = {m_.local(vec(Num::U, 4)), false, 0};
    if (special) { in_special_.push_back({reg, o.mask, SystemValue(in.extra.at(0))}); return; }
    for (Slot& s : in_slots_) if (s.reg == reg) { s.mask |= o.mask; return; }
    const bool vertex = s_.kind == ShaderKind::Vertex;
    const Num n = vertex ? component_number(element(s_.inputs, reg, o.mask)) : Num::F;
    const Id var = m_.global(Input, vec(n, 4));
    m_.decorate(var, {DecLocation, reg});
    if (!vertex) {
        switch (dxbc::Interpolation(in.token >> 11 & 15)) {
            case dxbc::Interpolation::Constant: m_.decorate(var, {DecFlat}); break;
            case dxbc::Interpolation::LinearCentroid: m_.decorate(var, {DecCentroid}); break;
            case dxbc::Interpolation::NoPerspective: m_.decorate(var, {DecNoPerspective}); break;
            case dxbc::Interpolation::NoPerspectiveCentroid: m_.decorate(var, {DecNoPerspective}); m_.decorate(var, {DecCentroid}); break;
            case dxbc::Interpolation::NoPerspectiveSample: m_.decorate(var, {DecNoPerspective}); [[fallthrough]];
            case dxbc::Interpolation::LinearSample: m_.decorate(var, {DecSample}); m_.capability(CapSampleRateShading); break;
            default: break;
        }
    }
    in_slots_.push_back({reg, o.mask, var, n});
}

void Translator::declare_output(const In& in) {
    const Operand& o = in.operands.at(0);
    if (o.type == OT::OutputDepth || o.type == OT::OutputDepthGreaterEqual || o.type == OT::OutputDepthLessEqual) {
        depth_var_ = m_.local(m_.t_float(), m_.f32(0)); depth_kind_ = o.type; out_.writes_depth = true; return;
    }
    if (o.type == OT::OutputCoverage) { coverage_var_ = m_.local(m_.t_uint(), m_.u32(0xffffffff)); return; }
    if (o.type != OT::Output) fail("output declaration");
    const uint32_t reg = o.index.back().offset;
    if (!outputs_.contains(reg)) outputs_[reg] = {m_.local(vec(Num::U, 4), m_.null_of(vec(Num::U, 4))), false, 0};
    if (in.op == Op::dcl_output_siv || in.op == Op::dcl_output_sgv) { out_special_.push_back({reg, o.mask, SystemValue(in.extra.at(0))}); return; }
    for (Slot& s : out_slots_) if (s.reg == reg) { s.mask |= o.mask; return; }
    uint32_t location = reg;
    Num n = Num::F;
    if (s_.kind == ShaderKind::Pixel) {
        const dxbc::SignatureElement* e = element(s_.outputs, reg, o.mask);
        if (e) { location = e->semantic_index; n = component_number(e); }
        out_.color_outputs |= 1u << (location & 31);
    }
    const Id var = m_.global(Output, vec(n, 4));
    m_.decorate(var, {DecLocation, location});
    out_slots_.push_back({reg, o.mask, var, n});
}

void Translator::declare_interface() {
    // Registers that are indexed at run time live in one array each range. They come last in the token stream, so they are looked for first.
    for (const In& in : s_.instructions) {
        if (in.op == Op::dcl_gs_input_primitive) gs_input_primitive_ = in.token >> 11 & 0x3f;
        if (in.op != Op::dcl_index_range) continue;
        const Operand& o = in.operands.at(0);
        const uint32_t base = o.index.back().offset, count = in.extra.at(0);
        if (s_.kind == ShaderKind::Geometry && o.type == OT::Input) fail("geometry shader input range");
        if (count == 0 || count > 64) fail("index range size");
        const Id t = m_.t_array(vec(Num::U, 4), count), var = m_.local(t, m_.null_of(t));
        auto& regs = o.type == OT::Input ? inputs_ : outputs_;
        for (uint32_t i = 0; i < count; ++i) regs[base + i] = {var, true, base};
    }
    uint32_t clip = 0, cull = 0;
    for (const In& in : s_.instructions) {
        switch (in.op) {
            case Op::dcl_input: case Op::dcl_input_sgv: case Op::dcl_input_siv: case Op::dcl_input_ps: case Op::dcl_input_ps_sgv: case Op::dcl_input_ps_siv: declare_input(in); break;
            case Op::dcl_output: case Op::dcl_output_sgv: case Op::dcl_output_siv: declare_output(in); break;
            default: break;
        }
    }
    for (const Special& s : out_special_) {
        if (s.value == SystemValue::ClipDistance) clip += bits(s.mask);
        if (s.value == SystemValue::CullDistance) cull += bits(s.mask);
    }
    const auto out_builtin = [&](uint32_t b, Id t) { const Id v = m_.global(Output, t); m_.decorate(v, {DecBuiltIn, b}); out_builtins_[b] = v; return v; };
    for (const Special& s : out_special_) {
        if (s.value == SystemValue::Position && !out_builtins_.contains(BiPosition)) m_.decorate(out_builtin(BiPosition, vec(Num::F, 4)), {DecInvariant});
        if (s.value == SystemValue::RenderTargetArrayIndex || s.value == SystemValue::ViewportArrayIndex) {
            if (s_.kind != ShaderKind::Geometry) fail("render target array index outside a geometry shader");
            if (s.value == SystemValue::ViewportArrayIndex) m_.capability(CapMultiViewport);
            out_builtin(s.value == SystemValue::ViewportArrayIndex ? BiViewportIndex : BiLayer, m_.t_int());
        }
    }
    // Points of Direct3D are one pixel; without this their size is undefined. Any vertex shader may be drawn with points.
    bool points = s_.kind == ShaderKind::Vertex;
    for (const In& in : s_.instructions) if (in.op == Op::dcl_gs_output_topology && (in.token >> 11 & 0x7f) == 1) { points = true; m_.capability(CapGeometryPointSize); }
    if (points) out_builtin(BiPointSize, m_.t_float());
    if (clip) { m_.capability(CapClipDistance); out_builtin(BiClipDistance, m_.t_array(m_.t_float(), clip)); }
    if (cull) { m_.capability(CapCullDistance); out_builtin(BiCullDistance, m_.t_array(m_.t_float(), cull)); }
    if (depth_var_) {
        out_builtin(BiFragDepth, m_.t_float());
        m_.execution_mode({12});   // DepthReplacing
        if (depth_kind_ == OT::OutputDepthGreaterEqual) m_.execution_mode({14});
        if (depth_kind_ == OT::OutputDepthLessEqual) m_.execution_mode({15});
    }
    if (coverage_var_) out_builtin(BiSampleMask, m_.t_array(m_.t_int(), 1));
    if (s_.kind == ShaderKind::Vertex) {
        for (const dxbc::SignatureElement& e : s_.inputs) {
            bool attribute = false;
            for (const Slot& s : in_slots_) attribute |= s.reg == e.reg && (s.mask & e.mask);
            if (attribute) out_.inputs.push_back({e.semantic, e.semantic_index, e.reg, e.component_type, e.mask});
        }
    }
}

Id Translator::builtin_input(uint32_t b, Num n, uint32_t count) {
    Id& var = builtins_[b];
    const bool array = b == BiSampleMask;
    const Id t = b == BiFrontFacing ? m_.t_bool() : array ? m_.t_array(m_.t_int(), 1) : vec(n, count);
    if (!var) {
        var = m_.global(Input, t);
        m_.decorate(var, {DecBuiltIn, b});
        if (s_.kind == ShaderKind::Pixel && n != Num::F && b != BiFrontFacing) m_.decorate(var, {DecFlat});
        if (b == BiPrimitiveId && s_.kind == ShaderKind::Pixel) m_.capability(CapGeometry);
        if (b == BiSampleId) m_.capability(CapSampleRateShading);
        if (b == BiBaseVertex || b == BiBaseInstance) { m_.capability(CapDrawParameters); m_.extension("SPV_KHR_shader_draw_parameters"); }
    }
    if (array) return cast(m_.op_id(OpLoad, m_.t_int(), {m_.op_id(OpAccessChain, m_.t_ptr(Input, m_.t_int()), {var, m_.u32(0)})}), Num::I, Num::U, 1);
    return m_.op_id(OpLoad, t, {var});
}

Id Translator::system_input(SystemValue v) {
    const auto index = [&](uint32_t b, uint32_t base) {
        Id i = builtin_input(b, Num::I, 1);
        if (o_.draw_parameters) i = m_.op_id(OpISub, m_.t_int(), {i, builtin_input(base, Num::I, 1)});
        return cast(i, Num::I, Num::U, 1);
    };
    switch (v) {
        case SystemValue::VertexId: out_.uses_vertex_id = true; return index(BiVertexIndex, BiBaseVertex);
        case SystemValue::InstanceId: out_.uses_instance_id = true; return index(BiInstanceIndex, BiBaseInstance);
        case SystemValue::PrimitiveId: return cast(builtin_input(BiPrimitiveId, Num::I, 1), Num::I, Num::U, 1);
        case SystemValue::SampleIndex: return cast(builtin_input(BiSampleId, Num::I, 1), Num::I, Num::U, 1);
        case SystemValue::IsFrontFace: return m_.op_id(OpSelect, m_.t_uint(), {builtin_input(BiFrontFacing, Num::U, 1), m_.u32(0xffffffff), m_.u32(0)});
        case SystemValue::RenderTargetArrayIndex: m_.capability(CapGeometry); return cast(builtin_input(BiLayer, Num::I, 1), Num::I, Num::U, 1);
        default: fail("input system value " + std::to_string(uint32_t(v)));
    }
}

void Translator::prologue() {
    const auto target = [&](uint32_t reg) {
        const Register& r = inputs_.at(reg);
        return r.array ? m_.op_id(OpAccessChain, m_.t_ptr(Function, vec(Num::U, 4)), {r.var, m_.u32(reg - r.base)}) : r.var;
    };
    static constexpr std::array<uint8_t, 4> identity{0, 1, 2, 3};
    for (const Slot& s : in_slots_) m_.op(OpStore, {target(s.reg), cast(m_.op_id(OpLoad, vec(s.type, 4), {s.var}), s.type, Num::U, 4)});
    for (const Special& s : in_special_) {
        if (s.value != SystemValue::Position) { store_masked(target(s.reg), s.mask, splat(system_input(s.value), Num::U, bits(s.mask))); continue; }
        // SV_Position in a pixel shader: w is the interpolated w, SPIR-V has its reciprocal
        const Id frag = builtin_input(BiFragCoord, Num::F, 4), rw = m_.op_id(OpCompositeExtract, m_.t_float(), {frag, 3});
        const Id w = m_.op_id(OpFDiv, m_.t_float(), {m_.f32(1), rw});
        const Id xyz = m_.op_id(OpVectorShuffle, vec(Num::F, 3), {frag, frag, 0, 1, 2});
        const Id v = cast(m_.op_id(OpCompositeConstruct, vec(Num::F, 4), {xyz, w}), Num::F, Num::U, 4);
        store_masked(target(s.reg), s.mask, pick(v, identity, s.mask, Num::U));
    }
}

void Translator::epilogue() {
    const auto value = [&](uint32_t reg) {
        const Register& r = outputs_.at(reg);
        const Id p = r.array ? m_.op_id(OpAccessChain, m_.t_ptr(Function, vec(Num::U, 4)), {r.var, m_.u32(reg - r.base)}) : r.var;
        return m_.op_id(OpLoad, vec(Num::U, 4), {p});
    };
    for (const Slot& s : out_slots_) m_.op(OpStore, {s.var, cast(value(s.reg), Num::U, s.type, 4)});
    if (out_builtins_.contains(BiPointSize)) m_.op(OpStore, {out_builtins_.at(BiPointSize), m_.f32(1)});
    uint32_t clip = 0, cull = 0;
    for (const Special& s : out_special_) {
        const Id v = value(s.reg);
        if (s.value == SystemValue::Position) { m_.op(OpStore, {out_builtins_.at(BiPosition), cast(v, Num::U, Num::F, 4)}); continue; }
        for (uint32_t c = 0; c < 4; ++c) {
            if (!(s.mask >> c & 1)) continue;
            const Id e = m_.op_id(OpCompositeExtract, m_.t_uint(), {v, c});
            if (s.value == SystemValue::ClipDistance || s.value == SystemValue::CullDistance) {
                const bool is_clip = s.value == SystemValue::ClipDistance;
                const Id p = m_.op_id(OpAccessChain, m_.t_ptr(Output, m_.t_float()), {out_builtins_.at(is_clip ? BiClipDistance : BiCullDistance), m_.u32(is_clip ? clip++ : cull++)});
                m_.op(OpStore, {p, cast(e, Num::U, Num::F, 1)});
            } else if (s.value == SystemValue::RenderTargetArrayIndex) m_.op(OpStore, {out_builtins_.at(BiLayer), cast(e, Num::U, Num::I, 1)});
            else if (s.value == SystemValue::ViewportArrayIndex) m_.op(OpStore, {out_builtins_.at(BiViewportIndex), cast(e, Num::U, Num::I, 1)});
            else fail("output system value " + std::to_string(uint32_t(s.value)));
        }
    }
    if (depth_var_) m_.op(OpStore, {out_builtins_.at(BiFragDepth), m_.op_id(OpLoad, m_.t_float(), {depth_var_})});
    if (coverage_var_) {
        const Id p = m_.op_id(OpAccessChain, m_.t_ptr(Output, m_.t_int()), {out_builtins_.at(BiSampleMask), m_.u32(0)});
        m_.op(OpStore, {p, cast(m_.op_id(OpLoad, m_.t_uint(), {coverage_var_}), Num::U, Num::I, 1)});
    }
}

}  // namespace nue::d3d11x
