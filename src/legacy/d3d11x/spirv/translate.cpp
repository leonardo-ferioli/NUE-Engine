// The driver of the translation: declarations, then instructions, then the module.
#include "spirv/translator.hpp"
#include <stdexcept>

namespace nue::d3d11x {
using namespace spv;
using dxbc::ShaderKind;

void Translator::run() {
    out_ = {};
    out_.kind = s_.kind;
    m_.capability(CapShader);
    uint32_t model = 0;
    switch (s_.kind) {
        case ShaderKind::Vertex: model = 0; break;
        case ShaderKind::Geometry: model = 3; m_.execution_mode({0, 1}); m_.capability(CapGeometry); break;
        case ShaderKind::Pixel: model = 4; m_.execution_mode({7}); break;   // OriginUpperLeft
        case ShaderKind::Compute: model = 5; break;
        default: fail("hull and domain shaders");
    }
    const Id uvec4 = vec(Num::U, 4);
    for (const In& in : s_.instructions) {
        switch (in.op) {
            case Op::dcl_temps:
                if (in.extra.at(0) > 4096) fail("temporary count");
                for (uint32_t i = 0; i < in.extra[0]; ++i) temps_[i] = {m_.local(uvec4, m_.null_of(uvec4)), false, 0};
                break;
            case Op::dcl_indexable_temp: {
                if (in.extra.at(1) == 0 || in.extra[1] > 4096) fail("indexable temporary size");
                const Id t = m_.t_array(uvec4, in.extra[1]);
                indexable_[in.extra[0]] = {m_.local(t, m_.null_of(t)), true, 0};
                break;
            }
            case Op::customdata: {
                if (in.data.empty() || in.data.size() % 4 || in.data.size() > 16384) fail("immediate constant buffer size");
                Words rows;
                for (size_t i = 0; i < in.data.size(); i += 4) rows.push_back(m_.constant(OpConstantComposite, uvec4, {m_.u32(in.data[i]), m_.u32(in.data[i + 1]), m_.u32(in.data[i + 2]), m_.u32(in.data[i + 3])}));
                const Id t = m_.t_array(uvec4, uint32_t(rows.size()));
                icb_ = m_.global(Private, t, m_.constant(OpConstantComposite, t, rows));
                break;
            }
            case Op::dcl_global_flags: if (s_.kind == ShaderKind::Pixel && (in.token >> 13 & 1)) m_.execution_mode({9}); break;   // EarlyFragmentTests
            case Op::dcl_thread_group:
                out_.group_size = {in.extra.at(0), in.extra.at(1), in.extra.at(2)};
                m_.execution_mode({17, in.extra[0], in.extra[1], in.extra[2]});
                break;
            case Op::dcl_max_output_vertex_count: m_.execution_mode({26, in.extra.at(0)}); break;
            case Op::dcl_gs_input_primitive: {
                const uint32_t p = in.token >> 11 & 0x3f;
                m_.execution_mode({p == 1 ? 19u : p == 2 ? 20u : p == 6 ? 21u : p == 7 ? 23u : 22u});
                break;
            }
            case Op::dcl_gs_output_topology: { const uint32_t p = in.token >> 11 & 0x7f; m_.execution_mode({p == 1 ? 27u : p == 3 ? 28u : 29u}); break; }
            default: break;
        }
    }
    declare_interface();
    declare_resources();
    prologue();

    for (const In& in : s_.instructions) {
        const uint32_t op = uint32_t(in.op);
        const bool declaration = (op >= 88 && op <= 106) || in.op == Op::dcl_stream || (op >= 155 && op <= 162) || in.op == Op::customdata || in.op == Op::nop || op == 206;
        if (declaration) { if (op == 206) fail("instanced geometry shader"); continue; }
        current_ = &in;
        const bool closes = in.op == Op::else_ || in.op == Op::endif || in.op == Op::endloop || in.op == Op::endswitch || in.op == Op::case_ || in.op == Op::default_;
        if (ended_ && !closes) label(m_.new_id());   // code after a break or return: never reached, but the block has to exist
        if (!flow(in) && !sampling(in) && !memory(in) && !alu(in)) fail("unknown instruction");
    }
    current_ = nullptr;
    if (!blocks_.empty()) fail("unclosed block");
    if (!ended_) do_return();
    out_.spirv = m_.finish(model);
}

TranslateResult translate(const dxbc::Shader& shader, const TranslateOptions& options, TranslatedShader& out) {
    Translator t(shader, options, out);
    std::string error;
    try { t.run(); return {true, {}}; }
    catch (const Unsupported& e) { error = e.what; }
    catch (const std::out_of_range&) { error = "malformed instruction"; }   // .at() on operands a damaged file does not have
    out = {};
    return {false, error + t.where()};
}

TranslateResult translate(std::span<const std::byte> container, const TranslateOptions& options, TranslatedShader& out) {
    dxbc::Shader s;
    if (const dxbc::ParseResult r = dxbc::parse(container, s); !r.ok) return {false, r.error};
    return translate(s, options, out);
}

}  // namespace nue::d3d11x
