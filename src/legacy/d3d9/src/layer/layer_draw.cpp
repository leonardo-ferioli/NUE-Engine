// Layer: draws. One gpu::DrawDesc is built per draw from the state shadow: program selection, vertex/index sources (static GPU buffers or transient
// copies of the ranges the draw reads), textures and samplers, constants, blend/depth/raster state.
#include "layer/layer.hpp"
#include <algorithm>
#include <chrono>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace nue::d3d9 {
using namespace k;

namespace {
float as_float(uint32_t bits) { float f; std::memcpy(&f, &bits, 4); return f; }

gpu::Compare compare_of(uint32_t v) {
    switch (v) {
    case cmp_never: return gpu::Compare::never; case cmp_less: return gpu::Compare::less; case cmp_equal: return gpu::Compare::equal;
    case cmp_lessequal: return gpu::Compare::less_equal; case cmp_greater: return gpu::Compare::greater; case cmp_notequal: return gpu::Compare::not_equal;
    case cmp_greaterequal: return gpu::Compare::greater_equal; default: return gpu::Compare::always;
    }
}
gpu::StencilOp stencil_op_of(uint32_t v) {
    switch (v) {
    case stencil_zero: return gpu::StencilOp::zero; case stencil_replace: return gpu::StencilOp::replace; case stencil_incrsat: return gpu::StencilOp::incr_sat;
    case stencil_decrsat: return gpu::StencilOp::decr_sat; case stencil_invert: return gpu::StencilOp::invert; case stencil_incr: return gpu::StencilOp::incr;
    case stencil_decr: return gpu::StencilOp::decr; default: return gpu::StencilOp::keep;
    }
}
gpu::BlendFactor blend_factor_of(uint32_t v, bool alpha_pair_dst, bool& both) {
    both = false;
    switch (v) {
    case blend_zero: return gpu::BlendFactor::zero; case blend_one: return gpu::BlendFactor::one; case blend_srccolor: return gpu::BlendFactor::src_color;
    case blend_invsrccolor: return gpu::BlendFactor::inv_src_color; case blend_srcalpha: return gpu::BlendFactor::src_alpha; case blend_invsrcalpha: return gpu::BlendFactor::inv_src_alpha;
    case blend_destalpha: return gpu::BlendFactor::dst_alpha; case blend_invdestalpha: return gpu::BlendFactor::inv_dst_alpha; case blend_destcolor: return gpu::BlendFactor::dst_color;
    case blend_invdestcolor: return gpu::BlendFactor::inv_dst_color; case blend_srcalphasat: return gpu::BlendFactor::src_alpha_sat;
    case blend_bothsrcalpha: both = true; return alpha_pair_dst ? gpu::BlendFactor::inv_src_alpha : gpu::BlendFactor::src_alpha;
    case blend_bothinvsrcalpha: both = true; return alpha_pair_dst ? gpu::BlendFactor::src_alpha : gpu::BlendFactor::inv_src_alpha;
    case blend_blendfactor: return gpu::BlendFactor::constant; case blend_invblendfactor: return gpu::BlendFactor::inv_constant;
    default: return gpu::BlendFactor::one;
    }
}
gpu::BlendOp blend_op_of(uint32_t v) {
    switch (v) { case blendop_subtract: return gpu::BlendOp::subtract; case blendop_revsubtract: return gpu::BlendOp::reverse_subtract; case blendop_min: return gpu::BlendOp::min;
                 case blendop_max: return gpu::BlendOp::max; default: return gpu::BlendOp::add; }
}
uint8_t address_of(uint32_t v) {
    switch (v) { case taddress_mirror: return 1; case taddress_clamp: return 2; case taddress_border: return 3; case taddress_mirroronce: return 4; default: return 0; }
}
uint32_t index_count_for(uint32_t primitive, uint32_t n) {
    switch (primitive) {
    case pt_pointlist: return n; case pt_linelist: return n * 2; case pt_linestrip: return n + 1; case pt_trianglelist: return n * 3;
    case pt_trianglestrip: case pt_trianglefan: return n + 2; default: return 0;
    }
}
gpu::Topology topology_of(uint32_t primitive) {
    switch (primitive) {
    case pt_pointlist: return gpu::Topology::points; case pt_linelist: return gpu::Topology::lines; case pt_linestrip: return gpu::Topology::line_strip;
    case pt_trianglestrip: return gpu::Topology::triangle_strip; default: return gpu::Topology::triangles;
    }
}

// The declaration Direct3D 9 builds implicitly for a fixed vertex format (D3DFVF_*).
Declaration declaration_from_fvf(uint32_t fvf) {
    Declaration d;
    uint16_t offset = 0;
    auto add = [&](uint8_t type, uint8_t usage, uint8_t index, uint16_t size) {
        DeclElement e{0, offset, type, usage, index};
        d.elements.push_back(e);
        d.attributes.push_back(gpu::VertexAttribute{0, offset, type, usage, index});
        if (type == dt_d3dcolor) d.bgra_attributes |= 1u << shader::bgfx_attribute_for(usage, index);
        if (type == dt_ubyte4) d.uint_attributes |= 1u << shader::bgfx_attribute_for(usage, index);
        offset = uint16_t(offset + size);
    };
    const uint32_t pos = fvf & fvf_posmask;
    uint32_t blend = 0;
    if (pos == fvf_xyzrhw) add(dt_float4, du_positiont, 0, 16);
    else if (pos == fvf_xyzw) add(dt_float4, du_position, 0, 16);
    else if (pos >= fvf_xyz) { add(dt_float3, du_position, 0, 12); if (pos >= fvf_xyzb1) blend = ((pos - fvf_xyz) >> 1); }
    if (blend) { const bool ubyte = (fvf & fvf_lastbeta_ubyte4) != 0; const uint32_t floats = ubyte ? blend - 1 : blend;
                 if (floats) add(uint8_t(dt_float1 + floats - 1), du_blendweight, 0, uint16_t(floats * 4));
                 if (ubyte) add(dt_ubyte4, du_blendindices, 0, 4); }
    if (fvf & fvf_normal) add(dt_float3, du_normal, 0, 12);
    if (fvf & fvf_psize) add(dt_float1, du_psize, 0, 4);
    if (fvf & fvf_diffuse) add(dt_d3dcolor, du_color, 0, 4);
    if (fvf & fvf_specular) add(dt_d3dcolor, du_color, 1, 4);
    const uint32_t tex_count = (fvf & fvf_texcountmask) >> fvf_texcountshift;
    for (uint32_t i = 0; i < tex_count; ++i) {
        const uint32_t size_code = (fvf >> (16 + 2 * i)) & 3;   // 0: 2D, 1: 3D, 2: 4D, 3: 1D
        const uint8_t type = size_code == 0 ? dt_float2 : size_code == 1 ? dt_float3 : size_code == 2 ? dt_float4 : dt_float1;
        add(type, du_texcoord, uint8_t(i), uint16_t((type + 1) * 4));
    }
    d.stream_mask = 1;
    finalize_declaration(d);
    return d;
}
}  // namespace

// ---- buffers --------------------------------------------------------------------------------------------------------------------------------

bool LayerImpl::buffer_is_dynamic(BufferObject& b) {
    if (b.usage & usage_dynamic) return true;
    if (b.score_frame != frame_) { const uint32_t decay = (frame_ - b.score_frame) / 4; b.score = b.score > decay ? b.score - decay : 0; b.score_frame = frame_; }
    return b.score >= 2;
}

gpu::Buffer LayerImpl::static_gpu_buffer(BufferObject& b) {
    if (b.gpu && b.gpu_version == b.version) { b.used_since_update = true; return b.gpu; }
    if (b.gpu) retired_buffers_.push_back(b.gpu);
    auto r = gpu_.create_static_buffer(Bytes(b.shadow.data(), b.shadow.size()), !b.index ? gpu::BufferKind::vertex : b.format_or_fvf == fmt_index32 ? gpu::BufferKind::index32 : gpu::BufferKind::index16);
    b.gpu = r ? r.value : gpu::Buffer{};
    if (!r) { ++stats_.buffer_create_failures; if (stats_.buffer_create_failures <= 20 || stats_.buffer_create_failures % 200 == 0) log("FAILED to create a static " + std::string(b.index ? "index" : "vertex") + " buffer of " + std::to_string(b.shadow.size()) + " bytes (failure " + std::to_string(stats_.buffer_create_failures) + "; its draws are skipped)"); }
    b.gpu_version = b.version;
    b.used_since_update = true;
    ++stats_.static_buffer_uploads;
    stats_.static_buffer_bytes += b.shadow.size();
    return b.gpu;
}

gpu::Buffer LayerImpl::transient_copy(BufferObject& source, uint32_t byte_offset, uint32_t bytes, uint32_t stride, uint32_t buffer_id) {
    source.used_since_update = true;
    const uint64_t h = (uint64_t(buffer_id) * 0x9E3779B97F4A7C15ull) ^ (uint64_t(source.version) * 0xC2B2AE3D27D4EB4Full) ^ (uint64_t(byte_offset) * 0x165667B19E3779F9ull) ^ (uint64_t(bytes) * 0x27D4EB2F165667C5ull);
    TransientEntry& slot = transient_cache_[(h >> 32) & (transient_cache_.size() - 1)];
    if (slot.frame == frame_ && slot.buffer == buffer_id && slot.version == source.version && slot.offset == byte_offset && slot.bytes == bytes) { ++stats_.transient_dedupe_hits; return slot.gpu; }
    MutableBytes out;
    auto r = gpu_.allocate_transient(bytes, stride, false, out);
    if (!r) return {};
    const uint64_t available = byte_offset < source.shadow.size() ? source.shadow.size() - byte_offset : 0;
    const size_t n = size_t(std::min<uint64_t>(available, bytes));
    std::memcpy(out.data(), source.shadow.data() + byte_offset, n);
    if (n < bytes) std::memset(out.data() + n, 0, bytes - n);
    ++stats_.transient_copies;
    stats_.transient_bytes += bytes;
    slot.buffer = buffer_id; slot.version = source.version; slot.offset = byte_offset; slot.bytes = bytes; slot.frame = frame_; slot.gpu = r.value;
    return r.value;
}

// ---- draws that fill their target ---------------------------------------------------------------------------------------------------------------

namespace {
// The vertex program writes the position only as a plain copy of its position input (mov oPos, vN, vN declared as position 0), with no flow control.
bool copies_position(const shader::Program& p) {
    if (p.major >= 3) return false;   // model 3 outputs are declared registers: not looked at
    int input = -1, writes = 0;
    bool plain = false;
    for (const shader::Instruction& in : p.code) {
        if (in.opcode == shader::op_dcl && in.has_dst && in.dst.type == shader::RegType::input && in.dcl_usage == 0 && in.dcl_index == 0) input = in.dst.index;
        switch (in.opcode) {
        case shader::op_if: case shader::op_ifc: case shader::op_loop: case shader::op_rep: case shader::op_call: case shader::op_callnz: case shader::op_label: case shader::op_breakc: case shader::op_breakp: return false;
        default: break;
        }
    }
    for (const shader::Instruction& in : p.code) {
        if (!in.has_dst || in.opcode == shader::op_dcl || in.opcode == shader::op_def || in.dst.type != shader::RegType::rast_out || in.dst.index != 0) continue;
        ++writes;
        const shader::SrcParam& s = in.src[0];
        plain = in.opcode == shader::op_mov && in.dst.mask == 0xF && !in.dst.modifiers && !in.dst.shift && !in.dst.relative && !in.predicated && !in.coissue &&
                in.src_count == 1 && s.type == shader::RegType::input && int(s.index) == input && s.modifier == shader::SrcModifier::none && !s.relative &&
                s.swizzle[0] == 0 && s.swizzle[1] == 1 && s.swizzle[2] == 2 && s.swizzle[3] == 3;
    }
    return input >= 0 && writes == 1 && plain;
}
// The pixel program may leave a pixel unwritten: texkill, or it writes depth (a depth test could then reject it).
bool may_keep_pixels(const shader::Program& p) {
    for (const shader::Instruction& in : p.code) if (in.opcode == shader::op_texkill || (in.has_dst && in.dst.type == shader::RegType::depth_out)) return true;
    return false;
}
}  // namespace

// A draw that writes every pixel of the viewport whatever was there: a quad of exactly (-1,-1)..(1,1), w = 1, depth within range, through a vertex
// program that copies the position (the layer's half-pixel shift then puts its left and top edges on the pixel centres of the first column and row,
// which the top-left rule of Direct3D 10+ and of the tiled GPUs covers, as Direct3D 9 did), not culled, solid, no scissor, no clip plane, no alpha
// test, no blending that reads the target (or ONE / ZERO), a pixel program that cannot drop a pixel. The rest (viewport, write mask, depth / stencil,
// sample count) is checked against the pass in ensure_pass. These are the effect passes of the game: one such quad per pass.
bool LayerImpl::draw_fills_viewport(uint32_t primitive, uint32_t primitive_count, int32_t base_vertex, uint32_t start_index, const uint8_t* up_vertices, uint32_t up_bytes, uint32_t up_stride) {
    const auto& rs = state_.rs;
    if (primitive_count != 2 || (primitive != 4 && primitive != 5 && primitive != 6)) return false;
    if (rs[rs_fillmode] != fill_solid || rs[rs_scissortestenable] || rs[rs_clipplaneenable] || rs[rs_alphatestenable]) return false;
    if (rs[rs_alphablendenable]) {
        const bool replaces = rs[rs_srcblend] == blend_one && rs[rs_destblend] == blend_zero && rs[rs_blendop] == blendop_add;
        const bool alpha_replaces = !rs[rs_separatealphablendenable] || (rs[rs_srcblendalpha] == blend_one && rs[rs_destblendalpha] == blend_zero && rs[rs_blendopalpha] == blendop_add);
        if (!replaces || !alpha_replaces) return false;
    }
    ShaderObject* vs = shaders_.get(state_.vertex_shader);
    ShaderObject* ps = shaders_.get(state_.pixel_shader);
    if (!vs || !vs->valid) return false;
    if (vs->position_copy < 0) vs->position_copy = copies_position(vs->program) ? 1 : 0;
    if (!vs->position_copy) return false;
    if (ps) { if (ps->keeps_pixels < 0) ps->keeps_pixels = may_keep_pixels(ps->program) ? 1 : 0; if (ps->keeps_pixels) return false; }
    // the position input of the vertices in draw order
    const Declaration* decl = declarations_.get(state_.declaration);
    if (!decl && state_.fvf) { auto it = fvf_declarations_.find(state_.fvf); if (it != fvf_declarations_.end()) decl = &it->second; }
    if (!decl) return false;
    const DeclElement* pos = nullptr;
    for (const DeclElement& e : decl->elements) if (e.usage == du_position && e.usage_index == 0) pos = &e;
    if (!pos || (pos->type != dt_float2 && pos->type != dt_float3 && pos->type != dt_float4)) return false;
    const uint32_t count = primitive == 4 ? 6 : 4;
    float v[6][4];
    if (!fetch_draw_vertices(*pos, count, base_vertex, start_index, up_vertices, up_bytes, up_stride, v)) return false;
    for (uint32_t i = 0; i < count; ++i) {
        if ((v[i][0] != -1.0f && v[i][0] != 1.0f) || (v[i][1] != -1.0f && v[i][1] != 1.0f) || v[i][3] != 1.0f || !(v[i][2] >= 0.0f && v[i][2] <= 1.0f)) return false;
    }
    // the triangles, as the primitive type makes them, must not be culled and must make the whole square
    uint32_t tri[2][3];
    if (primitive == 6) { tri[0][0] = 0; tri[0][1] = 1; tri[0][2] = 2; tri[1][0] = 0; tri[1][1] = 2; tri[1][2] = 3; }
    else if (primitive == 5) { tri[0][0] = 0; tri[0][1] = 1; tri[0][2] = 2; tri[1][0] = 1; tri[1][1] = 3; tri[1][2] = 2; }
    else { for (uint32_t t = 0; t < 2; ++t) for (uint32_t k = 0; k < 3; ++k) tri[t][k] = t * 3 + k; }
    int corner_hits[4] = {};   // (-1,-1) (1,-1) (1,1) (-1,1)
    auto corner = [&](uint32_t i) { const bool x = v[i][0] > 0, y = v[i][1] > 0; return !y ? (x ? 1 : 0) : (x ? 2 : 3); };
    for (uint32_t t = 0; t < 2; ++t) {
        const float* a = v[tri[t][0]]; const float* b = v[tri[t][1]]; const float* c = v[tri[t][2]];
        // in screen space (y down) a positive cross product is clockwise: Direct3D 9 culls counter-clockwise faces by default (D3DCULL_CCW)
        const float cross = (b[0] - a[0]) * (a[1] - c[1]) - (a[1] - b[1]) * (c[0] - a[0]);
        if (cross == 0.0f) return false;
        if ((rs[rs_cullmode] == cull_ccw && cross < 0.0f) || (rs[rs_cullmode] == cull_cw && cross > 0.0f)) return false;
        int seen = 0;
        for (uint32_t k = 0; k < 3; ++k) { const int cn = corner(tri[t][k]); if (seen & (1 << cn)) return false; seen |= 1 << cn; ++corner_hits[cn]; }
    }
    // two triangles of three distinct corners each cover the square when they share a diagonal: two corners used twice, opposite each other
    int twice = 0;
    for (int cn = 0; cn < 4; ++cn) { if (corner_hits[cn] == 0) return false; if (corner_hits[cn] == 2) twice |= 1 << cn; }
    return twice == 0x5 || twice == 0xA;
}

// The values of one element (float2 .. float4; missing components 0, w 1) of the first `count` vertices in draw order: from the user pointer, or
// through the index buffer from the vertex buffer's shadow.
bool LayerImpl::fetch_draw_vertices(const DeclElement& e, uint32_t count, int32_t base_vertex, uint32_t start_index, const uint8_t* up_vertices, uint32_t up_bytes, uint32_t up_stride, float out[6][4]) {
    if (e.type != dt_float2 && e.type != dt_float3 && e.type != dt_float4) return false;
    const uint32_t floats = e.type == dt_float4 ? 4 : e.type == dt_float3 ? 3 : 2;
    for (uint32_t i = 0; i < count; ++i) {
        const uint8_t* at = nullptr;
        if (up_vertices) {
            const size_t offset = size_t(i) * up_stride + e.offset;
            if (!up_stride || offset + floats * 4 > up_bytes) return false;
            at = up_vertices + offset;
        } else {
            const BufferObject* ib = buffers_.get(state_.index_buffer);
            const BufferObject* vb = buffers_.get(state_.streams[e.stream].buffer);
            if (!ib || !vb) return false;
            const bool wide = ib->format_or_fvf == fmt_index32;
            const size_t index_at = size_t(start_index + i) * (wide ? 4 : 2);
            if (index_at + (wide ? 4 : 2) > ib->shadow.size()) return false;
            uint32_t index = 0;
            std::memcpy(&index, ib->shadow.data() + index_at, wide ? 4 : 2);
            const int64_t vertex = int64_t(base_vertex) + index;
            const uint32_t stride = state_.streams[e.stream].stride;
            const int64_t offset = int64_t(state_.streams[e.stream].offset) + vertex * stride + e.offset;
            if (vertex < 0 || !stride || offset < 0 || uint64_t(offset) + floats * 4 > vb->shadow.size()) return false;
            at = reinterpret_cast<const uint8_t*>(vb->shadow.data()) + offset;
        }
        out[i][0] = out[i][1] = out[i][2] = 0.0f; out[i][3] = 1.0f;
        std::memcpy(out[i], at, floats * 4);
    }
    return true;
}

namespace {
// ps_1_x "tex t0" then "mov r0, t0" or "mul r0, t0, c0" (all components, no modifier): the colour of stage 0's texture, times c0 for the second form.
// Returns 0 (not this shape), 1 (mov) or 2 (mul by c0).
int texture_copy_shape(const shader::Program& p) {
    if (p.major != 1) return 0;
    std::vector<const shader::Instruction*> code;
    for (const shader::Instruction& in : p.code) if (in.opcode != shader::op_dcl && in.opcode != shader::op_comment && in.opcode != shader::op_end && in.opcode != shader::op_nop) code.push_back(&in);
    if (code.size() != 2) return 0;
    const shader::Instruction& t = *code[0];
    const shader::Instruction& m = *code[1];
    auto plain_dst = [](const shader::DstParam& d) { return d.mask == 0xF && !d.modifiers && !d.shift && !d.relative; };
    auto plain_src = [](const shader::SrcParam& s) { return s.modifier == shader::SrcModifier::none && !s.relative && s.swizzle[0] == 0 && s.swizzle[1] == 1 && s.swizzle[2] == 2 && s.swizzle[3] == 3; };
    if (t.opcode != shader::op_tex || !t.has_dst || t.dst.type != shader::RegType::addr_texture || t.dst.index != 0 || !plain_dst(t.dst) || t.coissue || t.predicated) return 0;
    if (!m.has_dst || m.dst.type != shader::RegType::temp || m.dst.index != 0 || !plain_dst(m.dst) || m.coissue || m.predicated) return 0;
    auto is_t0 = [&](const shader::SrcParam& s) { return s.type == shader::RegType::addr_texture && s.index == 0 && plain_src(s); };
    if (m.opcode == shader::op_mov && m.src_count == 1 && is_t0(m.src[0])) return 1;
    if (m.opcode == shader::op_mul && m.src_count == 2 && is_t0(m.src[0]) && m.src[1].type == shader::RegType::const_float && m.src[1].index == 0 && plain_src(m.src[1])) return 2;
    return 0;
}
// vs_1_x / 2_x: oT0 is written once, as a copy of the texture coordinate 0 input with at least x and y.
bool copies_texcoord0(const shader::Program& p) {
    if (p.major >= 3) return false;
    int input = -1, writes = 0;
    bool plain = false;
    for (const shader::Instruction& in : p.code) if (in.opcode == shader::op_dcl && in.has_dst && in.dst.type == shader::RegType::input && in.dcl_usage == 5 && in.dcl_index == 0) input = in.dst.index;
    for (const shader::Instruction& in : p.code) {
        if (!in.has_dst || in.opcode == shader::op_dcl || in.opcode == shader::op_def || in.dst.type != shader::RegType::texcoord_out || in.dst.index != 0) continue;
        ++writes;
        const shader::SrcParam& s = in.src[0];
        plain = in.opcode == shader::op_mov && (in.dst.mask & 0x3) == 0x3 && !in.dst.modifiers && !in.dst.shift && !in.predicated && in.src_count == 1 && s.type == shader::RegType::input &&
                int(s.index) == input && s.modifier == shader::SrcModifier::none && !s.relative && s.swizzle[0] == 0 && s.swizzle[1] == 1;
    }
    return input >= 0 && writes == 1 && plain;
}
}  // namespace

// A draw that fills its target (draw_fills_viewport, ensure_pass) and copies stage 0's texture onto it texel for texel: the pixel program is that
// texture's colour (times c0 = (1,1,1,1) exactly), the vertex program passes texture coordinate 0 through, the four corners' coordinates put every
// pixel centre on its texel's centre (within 1/512 texel: the filter then takes that texel alone, point or linear), the texture has the target's size and
// Direct3D format, one level sampled, no texture transform. The game's effect chain copies a target this way (passes 12 and 33 of the pass table).
// The adapter may then rename (bgfx_gpu.cpp, pass_plan.hpp). Returns the copied texture, or none.
gpu::Texture LayerImpl::exact_copy_source(uint32_t primitive, int32_t base_vertex, uint32_t start_index, const uint8_t* up_vertices, uint32_t up_bytes, uint32_t up_stride, const gpu::DrawDesc& d) {
    ShaderObject* vs = shaders_.get(state_.vertex_shader);
    ShaderObject* ps = shaders_.get(state_.pixel_shader);
    if (!vs || !ps || !vs->valid || !ps->valid) return {};
    const int shape = texture_copy_shape(ps->program);
    if (!shape || !copies_texcoord0(vs->program)) return {};
    if (shape == 2) { const Float4& c = state_.ps_constants[0]; if (c.x != 1.0f || c.y != 1.0f || c.z != 1.0f || c.w != 1.0f) return {}; }
    const TextureObject* t = textures_.get(state_.textures[0]);
    if (!t || !t->gpu || t->cube || !(d.textures[0] == t->gpu)) return {};
    if (t->levels != 1 && d.samplers[0].use_mips) return {};
    if (d.samplers[0].min > 1 || d.samplers[0].mag > 1 || state_.tss[0][tss_texturetransformflags]) return {};
    if (t->width != pass_attachments_.width || t->height != pass_attachments_.height) return {};
    uint32_t target_format = 0;
    if (SurfaceObject* s = surfaces_.get(state_.render_targets[0])) {
        target_format = s->kind == SurfaceObject::Kind::backbuffer ? params_.back_format : s->format;
        if (s->kind == SurfaceObject::Kind::texture_level) if (const TextureObject* tt = textures_.get(s->texture)) target_format = tt->format;
    }
    if (target_format != t->format) return {};
    const Declaration* decl = declarations_.get(state_.declaration);
    if (!decl && state_.fvf) { auto it = fvf_declarations_.find(state_.fvf); if (it != fvf_declarations_.end()) decl = &it->second; }
    if (!decl) return {};
    const DeclElement* pos = nullptr; const DeclElement* uv = nullptr;
    for (const DeclElement& e : decl->elements) { if (e.usage == du_position && e.usage_index == 0) pos = &e; if (e.usage == du_texcoord && e.usage_index == 0) uv = &e; }
    if (!pos || !uv) return {};
    const uint32_t count = primitive == 4 ? 6 : 4;
    float p[6][4], c[6][4];
    if (!fetch_draw_vertices(*pos, count, base_vertex, start_index, up_vertices, up_bytes, up_stride, p) ||
        !fetch_draw_vertices(*uv, count, base_vertex, start_index, up_vertices, up_bytes, up_stride, c)) return {};
    const double w = t->width, h = t->height;
    for (uint32_t i = 0; i < count; ++i) {
        const double u = (double(p[i][0]) + 1.0) * 0.5 + 0.5 / w, v = (1.0 - double(p[i][1])) * 0.5 + 0.5 / h;
        if (std::fabs(double(c[i][0]) - u) * w > 1.0 / 512.0 || std::fabs(double(c[i][1]) - v) * h > 1.0 / 512.0) return {};
    }
    return t->gpu;
}

// ---- programs -------------------------------------------------------------------------------------------------------------------------------

const shader::TranslateResult* LayerImpl::translate(ShaderObject& s, uint32_t, const shader::TranslateOptions& options, uint64_t options_key) {
    const TranslationKey key{s.hash, options_key};
    auto it = translations_.find(key);
    if (it != translations_.end()) return it->second.get();
    auto result = std::make_unique<shader::TranslateResult>();
    ++stats_.shader_translations;
    const auto start = std::chrono::steady_clock::now();
    const bool translated = shader::translate_to_spirv(s.program, options, *result);
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
    pending_translate_ms_ += ms; stats_.program_ms += ms;
    if (!translated) {
        ++stats_.shader_failures;
        log(std::string(s.vertex ? "vertex" : "pixel") + " shader translation failed: " + result->error);
        result.reset();
    }
    const shader::TranslateResult* raw = result.get();
    translations_[key] = std::move(result);
    return raw;
}

LayerImpl::DrawProgram LayerImpl::select_program(const Declaration* declaration, const DeviceState& st, ShaderObject* vs, ShaderObject* ps, bool vertex_fog_from_fixed_function) {
    DrawProgram out;
    if (!vs || !ps || !vs->valid || !ps->valid) return out;
    shader::TranslateOptions vo;
    vo.bgra_attributes = declaration ? declaration->bgra_attributes : 0;
    vo.uint_attributes = declaration ? declaration->uint_attributes : 0;
    vo.sint_attributes = declaration ? declaration->sint_attributes : 0;
    shader::TranslateOptions po;
    uint64_t po_key = 0;
    for (uint32_t i = 0; i < 16; ++i) {
        const TextureObject* t = textures_.get(st.textures[i]);
        po.sampler_dim[i] = t && t->cube ? 3 : 1;
        po_key |= uint64_t(po.sampler_dim[i] == 3 ? 1 : 0) << i;
    }
    for (uint32_t i = 0; i < 8; ++i) {
        const uint32_t flags = st.tss[i][tss_texturetransformflags];
        // D3DTTFF_PROJECTED divides by the last coordinate: the third when three coordinates are passed, otherwise the fourth
        po.projected[i] = (flags & 0x100) ? ((flags & 0xFF) == 3 ? 3 : 4) : 0;
        po_key |= uint64_t(po.projected[i] == 4 ? 2 : po.projected[i] == 3 ? 1 : 0) << (16 + 2 * i);
    }
    if (st.rs[rs_alphatestenable] && st.rs[rs_alphafunc] != cmp_always) po.alpha_func = uint8_t(st.rs[rs_alphafunc]);
    if (st.rs[rs_fogenable]) {
        if (st.rs[rs_fogtablemode] == 0 || vertex_fog_from_fixed_function) po.fog_mode = 1;
        else note_unsupported_literal("table fog with a pixel shader");
    }
    po_key |= uint64_t(po.alpha_func) << 32 | uint64_t(po.fog_mode) << 36;
    return program_for(*vs, *ps, vo, po, po_key, false);
}

// The program of two shaders translated with these options, made when it is new. `ahead`: made from the program list, not for a draw.
LayerImpl::DrawProgram LayerImpl::program_for(ShaderObject& vs_object, ShaderObject& ps_object, const shader::TranslateOptions& vo, const shader::TranslateOptions& po, uint64_t po_key, bool ahead) {
    DrawProgram out;
    ShaderObject* vs = &vs_object;
    ShaderObject* ps = &ps_object;
    out.vertex = translate(*vs, 0, vo, (uint64_t(vo.bgra_attributes) + 1) * 0x9E3779B97F4A7C15ull ^ (uint64_t(vo.uint_attributes) + 3) * 0xC2B2AE3D27D4EB4Full ^ (uint64_t(vo.sint_attributes) + 7) * 0x165667B19E3779F9ull);
    out.pixel = translate(*ps, 0, po, po_key | (1ull << 41));
    if (!out.vertex || !out.pixel) { pending_translate_ms_ = 0; return out; }
    const uint64_t key = (vs->hash * 0x9E3779B97F4A7C15ull) ^ (ps->hash + 0x7F4A7C15ull + (vs->hash << 6)) ^ (uint64_t(vo.bgra_attributes) << 7) ^ (uint64_t(vo.uint_attributes) * 0x2545F4914F6CDD1Dull) ^ (uint64_t(vo.sint_attributes) * 0x9E3779B97F4A7C15ull) ^ (po_key * 0xC2B2AE3D27D4EB4Full);
    auto found = programs_.find(key);
    if (found == programs_.end()) {
        gpu::ProgramDesc desc{key, out.vertex, out.pixel};
        const auto start = std::chrono::steady_clock::now();
        auto r = gpu_.create_program(desc);
        const double create_ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
        stats_.program_ms += create_ms;
        // a program made in the middle of a scene is a hitch: the slow ones are logged (the adapter's part includes the shader compiler when the
        // disk cache does not have it; the driver's own shader creation happens later, on the render thread)
        if (!ahead && pending_translate_ms_ + create_ms >= 2.0) {
            char text[200];
            std::snprintf(text, sizeof text, "new shader program %016llx in frame %u: %.1f ms (shader translation %.1f ms, adapter %.1f ms)", static_cast<unsigned long long>(key), frame_, pending_translate_ms_ + create_ms, pending_translate_ms_, create_ms);
            log(text);
        }
        pending_translate_ms_ = 0;
        if (!r) return out;
        found = programs_.emplace(key, r.value).first;
        ++stats_.programs;
        if (ahead) ++stats_.programs_ahead;
        // a program made at a draw goes to the list, so that the next run makes it ahead: its halves are game shaders (by hash) or generated
        // fixed-function shaders (by the bytes of their key, written as hex after "v:" / "p:")
        const auto fv = ff_keys_.find(vs->hash), fp = ff_keys_.find(ps->hash);
        const bool vs_known = fv != ff_keys_.end() || game_vs_.count(vs->hash), ps_known = fp != ff_keys_.end() || game_ps_.count(ps->hash);
        if (!ahead && !options_.program_list.empty() && vs_known && ps_known && !listed_keys_.count(key)) {
            listed_keys_[key] = true;
            ListedProgram l{vs->hash, ps->hash, vo.bgra_attributes, vo.uint_attributes, vo.sint_attributes, po_key, fv != ff_keys_.end() ? fv->second : std::string(), fp != ff_keys_.end() ? fp->second : std::string()};
            if (FILE* f = std::fopen(options_.program_list.c_str(), "ab")) {
                std::fprintf(f, "%016llx %016llx %x %x %x %016llx", static_cast<unsigned long long>(vs->hash), static_cast<unsigned long long>(ps->hash), vo.bgra_attributes, vo.uint_attributes, vo.sint_attributes, static_cast<unsigned long long>(po_key));
                auto hex = [&](const char* tag, const std::string& bytes) { if (bytes.empty()) return; std::fprintf(f, " %s:", tag); for (char c : bytes) std::fprintf(f, "%02x", unsigned(uint8_t(c))); };
                hex("v", l.ff_vs); hex("p", l.ff_ps);
                std::fprintf(f, "\n");
                std::fclose(f);
            }
            listed_programs_.push_back(std::move(l));
        }
    }
    out.program = found->second;
    out.ok = true;
    return out;
}

void LayerImpl::fill_vertex_fixup(float* fix, const Attachment& a) const {
    const Viewport& v = state_.viewport;
    const float W = float(std::max(a.width, 1u)), H = float(std::max(a.height, 1u));
    float vx = float(v.x), vy = float(v.y), vw = float(v.width), vh = float(v.height);
    if (!v.width || !v.height) { vx = vy = 0; vw = W; vh = H; }
    fix[0] = vw / W;                                  // scale x
    fix[1] = vh / H;                                  // scale y
    fix[2] = (2.0f * vx + vw) / W - 1.0f + 1.0f / W;   // bias x, plus the half-pixel shift of Direct3D 9
    fix[3] = 1.0f - (2.0f * vy + vh) / H - 1.0f / H;   // bias y
    fix[4] = v.max_z - v.min_z;                       // scale z
    fix[5] = v.min_z;                                 // bias z
    fix[6] = fix[7] = 0.0f;
}

void LayerImpl::fill_pixel_fixup(float* fix) const {
    const auto& rs = state_.rs;
    fix[0] = float(rs[rs_alpharef] & 0xFF);
    fix[1] = as_float(rs[rs_fogstart]); fix[2] = as_float(rs[rs_fogend]); fix[3] = as_float(rs[rs_fogdensity]);
    const uint32_t c = rs[rs_fogcolor];
    fix[4] = float((c >> 16) & 0xFF) / 255.0f; fix[5] = float((c >> 8) & 0xFF) / 255.0f; fix[6] = float(c & 0xFF) / 255.0f; fix[7] = float(c >> 24) / 255.0f;
}

void LayerImpl::collect_constants(std::vector<std::byte>& out, const Float4* regs, uint32_t available, const shader::TranslateResult& tr, const float* fix, const Int4* ints, const uint32_t* bools) {
    const uint32_t count = tr.constant_registers;
    out.resize(size_t(2 + count + tr.int_bool_registers) * 16);
    std::memcpy(out.data(), fix, 32);
    const uint32_t n = std::min(count, available);
    std::memcpy(out.data() + 32, regs, size_t(n) * 16);
    if (n < count) std::memset(out.data() + 32 + size_t(n) * 16, 0, size_t(count - n) * 16);
    if (tr.int_bool_registers && ints && bools) {   // integer registers as floats, then the booleans (x = 0 or 1)
        float* ib = reinterpret_cast<float*>(out.data() + 32 + size_t(count) * 16);
        for (int i = 0; i < 16; ++i) { ib[i * 4] = float(ints[i].x); ib[i * 4 + 1] = float(ints[i].y); ib[i * 4 + 2] = float(ints[i].z); ib[i * 4 + 3] = float(ints[i].w); }
        for (int i = 0; i < 16; ++i) { ib[(16 + i) * 4] = bools[i] ? 1.0f : 0.0f; ib[(16 + i) * 4 + 1] = ib[(16 + i) * 4 + 2] = ib[(16 + i) * 4 + 3] = 0.0f; }
    }
    stats_.constants_bytes += out.size();
}

// ---- state translation ----------------------------------------------------------------------------------------------------------------------

gpu::SamplerDesc LayerImpl::sampler_desc(uint32_t slot) const {
    const auto& s = state_.ss[slot];
    gpu::SamplerDesc d;
    const uint32_t minf = s[ss_minfilter], magf = s[ss_magfilter], mipf = s[ss_mipfilter];
    d.min = minf == texf_anisotropic ? 2 : minf == texf_point || minf == texf_none ? 0 : 1;
    d.mag = (magf == texf_point || magf == texf_none) ? 0 : 1;
    d.mip = mipf == texf_linear ? 1 : 0;
    d.use_mips = mipf != texf_none;
    d.max_mip_level = uint8_t(std::min<uint32_t>(s[ss_maxmiplevel], 15));
    d.address_u = address_of(s[ss_addressu]); d.address_v = address_of(s[ss_addressv]); d.address_w = address_of(s[ss_addressw]);
    d.max_aniso = uint8_t(std::clamp<uint32_t>(s[ss_maxanisotropy], 1, 16));
    d.lod_bias = as_float(s[ss_mipmaplodbias]);
    d.border_argb = s[ss_bordercolor];
    return d;
}

void LayerImpl::fill_states(gpu::DrawDesc& d) const {
    const auto& rs = state_.rs;
    d.blend.enable = rs[rs_alphablendenable] != 0;
    bool both = false;
    d.blend.src = blend_factor_of(rs[rs_srcblend], false, both);
    d.blend.dst = blend_factor_of(rs[rs_destblend], true, both);
    d.blend.op = blend_op_of(rs[rs_blendop]);
    if (rs[rs_srcblend] == blend_bothsrcalpha) { d.blend.src = gpu::BlendFactor::src_alpha; d.blend.dst = gpu::BlendFactor::inv_src_alpha; }
    if (rs[rs_srcblend] == blend_bothinvsrcalpha) { d.blend.src = gpu::BlendFactor::inv_src_alpha; d.blend.dst = gpu::BlendFactor::src_alpha; }
    if (rs[rs_separatealphablendenable]) {
        d.blend.src_alpha = blend_factor_of(rs[rs_srcblendalpha], false, both);
        d.blend.dst_alpha = blend_factor_of(rs[rs_destblendalpha], true, both);
        d.blend.op_alpha = blend_op_of(rs[rs_blendopalpha]);
    } else {
        d.blend.src_alpha = d.blend.src; d.blend.dst_alpha = d.blend.dst; d.blend.op_alpha = d.blend.op;
    }
    d.blend.write_mask = uint8_t(rs[rs_colorwriteenable] & (pass_attachments_.alpha ? 0xF : 0x7));   // no alpha channel: alpha stays 1
    d.blend.constant_argb = rs[rs_blendfactor];
    const bool has_depth = bool(pass_.depth_stencil);
    d.depth_stencil.depth_test = rs[rs_zenable] != 0 && has_depth;
    d.depth_stencil.depth_write = rs[rs_zwriteenable] != 0 && has_depth;
    d.depth_stencil.depth_func = compare_of(rs[rs_zfunc]);
    d.depth_stencil.stencil = rs[rs_stencilenable] != 0 && has_depth;
    d.depth_stencil.stencil_func = compare_of(rs[rs_stencilfunc]);
    d.depth_stencil.stencil_fail = stencil_op_of(rs[rs_stencilfail]);
    d.depth_stencil.stencil_depth_fail = stencil_op_of(rs[rs_stencilzfail]);
    d.depth_stencil.stencil_pass = stencil_op_of(rs[rs_stencilpass]);
    d.depth_stencil.stencil_ref = uint8_t(rs[rs_stencilref]);
    d.depth_stencil.stencil_read_mask = uint8_t(rs[rs_stencilmask]);
    d.depth_stencil.stencil_write_mask = uint8_t(rs[rs_stencilwritemask]);
    d.raster.cull = rs[rs_cullmode] == cull_none ? gpu::Cull::none : rs[rs_cullmode] == cull_cw ? gpu::Cull::cw : gpu::Cull::ccw;
    d.raster.wireframe = rs[rs_fillmode] == fill_wireframe;
    d.raster.depth_bias = as_float(rs[rs_depthbias]);
    d.raster.slope_scale_bias = as_float(rs[rs_slopescaledepthbias]);
}

gpu::Texture LayerImpl::dummy_texture(bool cube) {
    gpu::Texture& slot = cube ? dummy_cube_ : dummy_2d_;
    if (slot) return slot;
    auto r = gpu_.create_texture(1, 1, 1, gpu::Format::rgba8, false, cube);
    if (!r) return {};
    slot = r.value;
    const uint8_t texel[4] = {0, 0, 0, 255};
    for (uint32_t face = 0; face < (cube ? 6u : 1u); ++face) gpu_.update_texture(slot, 0, face, nullptr, Bytes(reinterpret_cast<const std::byte*>(texel), 4), 4);
    return slot;
}

// ---- the draw -------------------------------------------------------------------------------------------------------------------------------

void LayerImpl::draw_indexed(uint32_t primitive, int32_t base_vertex, uint32_t min_vertex, uint32_t vertex_count, uint32_t start_index, uint32_t primitive_count) {
    do_draw(primitive, base_vertex, min_vertex, vertex_count, start_index, primitive_count, nullptr, 0, 0);
}

void LayerImpl::draw_up(uint32_t primitive, uint32_t primitive_count, Bytes vertices, uint32_t stride) {
    ++stats_.draw_up;
    do_draw(primitive, 0, 0, 0, 0, primitive_count, reinterpret_cast<const uint8_t*>(vertices.data()), uint32_t(vertices.size()), stride);
}

void LayerImpl::do_draw(uint32_t primitive, int32_t base_vertex, uint32_t min_vertex, uint32_t vertex_count, uint32_t start_index, uint32_t primitive_count,
                        const uint8_t* up_vertices, uint32_t up_bytes, uint32_t up_stride) {
    ++stats_.draws;
    if ((stats_.draws - 1 < options_.debug_draw_first || stats_.draws - 1 > options_.debug_draw_last) && stats_.draws - 1 != options_.debug_draw_also) return;
    static const char* skip = std::getenv("NUE_SKIP_DRAWS");
    if (skip) {   // debugging aid: "a-b" skips draws a..b
        static unsigned long long lo = 1, hi = 0;
        static bool parsed = false;
        if (!parsed) { std::sscanf(skip, "%llu-%llu", &lo, &hi); parsed = true; }
        if (stats_.draws - 1 >= lo && stats_.draws - 1 <= hi) return;
    }
    if (primitive < 8) ++stats_.draw_by_primitive[primitive];
    if (options_.debug_draw_first == options_.debug_draw_last && options_.log) {
        char text[512];
        std::snprintf(text, sizeof text, "DRAW %llu: prim %u base %d min %u count %u start %u primcount %u up %d stride %u vs %u ps %u decl %u fvf %x ib %u streams: %u/%u/%u %u/%u/%u",
                      (unsigned long long)(stats_.draws - 1), primitive, base_vertex, min_vertex, vertex_count, start_index, primitive_count, up_vertices ? 1 : 0, up_stride, state_.vertex_shader, state_.pixel_shader,
                      state_.declaration, state_.fvf, state_.index_buffer, state_.streams[0].buffer, state_.streams[0].offset, state_.streams[0].stride, state_.streams[1].buffer, state_.streams[1].offset, state_.streams[1].stride);
        log(text);
        std::snprintf(text, sizeof text, "  states: z %u zw %u zfunc %u cull %u ablend %u src %u dst %u atest %u afunc %u aref %u cw %u stencil %u clipplane %u fog %u depthbias %x rt0 %u ds %u vp %u,%u %ux%u %f-%f",
                      state_.rs[rs_zenable], state_.rs[rs_zwriteenable], state_.rs[rs_zfunc], state_.rs[rs_cullmode], state_.rs[rs_alphablendenable], state_.rs[rs_srcblend], state_.rs[rs_destblend], state_.rs[rs_alphatestenable],
                      state_.rs[rs_alphafunc], state_.rs[rs_alpharef], state_.rs[rs_colorwriteenable], state_.rs[rs_stencilenable], state_.rs[rs_clipplaneenable], state_.rs[rs_fogenable], state_.rs[rs_depthbias],
                      state_.render_targets[0], state_.depth_stencil, state_.viewport.x, state_.viewport.y, state_.viewport.width, state_.viewport.height, state_.viewport.min_z, state_.viewport.max_z);
        log(text);
        if (const Declaration* dd = declarations_.get(state_.declaration)) for (const auto& e : dd->elements) {
            std::snprintf(text, sizeof text, "  element stream %u offset %u type %u usage %u/%u", e.stream, e.offset, e.type, e.usage, e.usage_index);
            log(text);
        }
        for (uint32_t i = 0; i < 4; ++i) if (const TextureObject* t = textures_.get(state_.textures[i])) {
            std::snprintf(text, sizeof text, "  tex%u: id %u (gpu %u, pass colour0 gpu %u) %ux%u levels %u usage %u fmt %u cube %d | filter min %u mag %u mip %u addr %u/%u | tss flags %x tci %x", i, state_.textures[i], t->gpu.value, pass_.colors[0].value, t->width, t->height, t->levels, t->usage, t->format, t->cube ? 1 : 0,
                          state_.ss[i][ss_minfilter], state_.ss[i][ss_magfilter], state_.ss[i][ss_mipfilter], state_.ss[i][ss_addressu], state_.ss[i][ss_addressv], state_.tss[i][tss_texturetransformflags], state_.tss[i][tss_texcoordindex]);
            log(text);
        }
        std::snprintf(text, sizeof text, "  blend factor %08x srcalpha %u dstalpha %u sepalpha %u op %u", state_.rs[rs_blendfactor], state_.rs[rs_srcblendalpha], state_.rs[rs_destblendalpha], state_.rs[rs_separatealphablendenable], state_.rs[rs_blendop]);
        log(text);
        for (uint32_t i = 0; i < 4; ++i) {
            const Float4& c = state_.ps_constants[i];
            std::snprintf(text, sizeof text, "  ps c%u = %g %g %g %g", i, c.x, c.y, c.z, c.w);
            log(text);
        }
        if (auto* v = shaders_.get(state_.vertex_shader)) log(std::string("VS:") + char(10) + shader::disassemble(v->program));
        if (auto* p = shaders_.get(state_.pixel_shader)) log(std::string("PS:") + char(10) + shader::disassemble(p->program));
    }
    if (options_.debug_record_draws) {
        char text[400];
        std::snprintf(text, sizeof text, "draw %llu prim %u count %u vs %u ps %u fvf %x ib %u blend %u/%u/%u z %u/%u/%u rt %u tex0 %u tex1 %u tex2 %u tex3 %u vp %ux%u | gpu rt %u tex0 %u tex1 %u tex2 %u tex3 %u",
                      (unsigned long long)(stats_.draws - 1), primitive, primitive_count, state_.vertex_shader, state_.pixel_shader, state_.fvf, state_.index_buffer, state_.rs[rs_alphablendenable], state_.rs[rs_srcblend],
                      state_.rs[rs_destblend], state_.rs[rs_zenable], state_.rs[rs_zwriteenable], state_.rs[rs_zfunc], state_.render_targets[0], state_.textures[0], state_.textures[1], state_.textures[2], state_.textures[3],
                      state_.viewport.width, state_.viewport.height, resolve_attachments().color[0].value,
                      textures_.get(state_.textures[0]) ? textures_.get(state_.textures[0])->gpu.value : 0u, textures_.get(state_.textures[1]) ? textures_.get(state_.textures[1])->gpu.value : 0u,
                      textures_.get(state_.textures[2]) ? textures_.get(state_.textures[2])->gpu.value : 0u, textures_.get(state_.textures[3]) ? textures_.get(state_.textures[3])->gpu.value : 0u);
        recent_.push_back(text);
        static const size_t keep = std::getenv("NUE_RECENT_COUNT") ? size_t(std::atoi(std::getenv("NUE_RECENT_COUNT"))) : 14;
        if (recent_.size() > keep) recent_.pop_front();
    }
    const bool up = up_vertices != nullptr;
    if (!primitive_count || primitive < 1 || primitive > 6) return;

    // the first draw of a pass that fills the target: the pass does not need what the target held (ensure_pass)
    const bool first = !pass_open_ || !pass_submitted_ || !(PassKey{state_.render_targets, state_.depth_stencil, surface_generation_} == pass_key_);
    const bool fills = first && draw_fills_viewport(primitive, primitive_count, base_vertex, start_index, up_vertices, up_bytes, up_stride);
    ensure_pass(fills);
    if (!pass_open_) { ++stats_.draws_skipped; return; }
    uint64_t t_phase = clock_ns();
    const uint64_t t_begin = t_phase;
    ShaderObject* vs; ShaderObject* ps; bool ff_vertex, ff_pixel;
    const Declaration* decl;
    DrawProgram program;
    if (program_cache_.valid && program_cache_.epoch == program_epoch_) {
        vs = program_cache_.vs; ps = program_cache_.ps; ff_vertex = program_cache_.ff_vertex; ff_pixel = program_cache_.ff_pixel; decl = program_cache_.decl; program = program_cache_.program;
        if (ff_vertex || ff_pixel) ++stats_.draws_fixed_function;
    } else {
        ++prof_[6];
        vs = shaders_.get(state_.vertex_shader);
        ps = shaders_.get(state_.pixel_shader);
        ff_vertex = vs == nullptr; ff_pixel = ps == nullptr;
        decl = declarations_.get(state_.declaration);
        if (!decl && state_.fvf) {
            auto cached = fvf_declarations_.find(state_.fvf);
            if (cached == fvf_declarations_.end()) cached = fvf_declarations_.emplace(state_.fvf, declaration_from_fvf(state_.fvf)).first;
            decl = &cached->second;
        }
        if (!decl) { ++stats_.draws_skipped; return; }
        if (ff_vertex || ff_pixel) {
            ++stats_.draws_fixed_function;
            if (ff_vertex) vs = fixed_function_vertex(*decl);
            if (ff_pixel) ps = fixed_function_pixel();
        }
        program = select_program(decl, state_, vs, ps, ff_vertex);
        program_uses_ff_ = ff_vertex || ff_pixel;
        program_cache_ = ProgramCache{true, program_epoch_, decl, vs, ps, ff_vertex, ff_pixel, program};
    }
    // Debugging aid (NUE_VERIFY_DRAW_CACHE=1): every draw selects its program and collects its constants again and compares them with what the
    // caches gave (program_epoch_, vs_version_ / ps_version_); a difference is a missing invalidation and is logged.
    static const bool verify = std::getenv("NUE_VERIFY_DRAW_CACHE") != nullptr;
    if (verify) {
        static bool announced = false;
        if (!announced) { announced = true; log("draw cache verification on (NUE_VERIFY_DRAW_CACHE)"); }
        ShaderObject* fvs = shaders_.get(state_.vertex_shader);
        ShaderObject* fps = shaders_.get(state_.pixel_shader);
        const Declaration* fdecl = declarations_.get(state_.declaration);
        if (!fdecl && state_.fvf) { auto c = fvf_declarations_.find(state_.fvf); if (c != fvf_declarations_.end()) fdecl = &c->second; }
        if (fdecl) {
            if (!fvs) fvs = fixed_function_vertex(*fdecl);
            if (!fps) fps = fixed_function_pixel();
            const DrawProgram fresh = select_program(fdecl, state_, fvs, fps, !shaders_.get(state_.vertex_shader));
            if (fresh.ok != program.ok || fresh.program.value != program.program.value || fresh.vertex != program.vertex || fresh.pixel != program.pixel || fdecl != decl) {
                ++stats_.verify_mismatches;
                if (stats_.verify_mismatches <= 20) log("draw cache verification: draw " + std::to_string(stats_.draws) + " got another program than a fresh selection gives");
            }
        }
    }
    if (!program.ok) { ++stats_.draws_skipped; return; }
    if (options_.profile) { const uint64_t n = clock_ns(); prof_[1] += n - t_phase; t_phase = n; }

    gpu::DrawDesc d;
    d.program = program.program;
    d.topology = topology_of(primitive);
    d.layout = std::span<const gpu::VertexAttribute>(decl->attributes);
    const bool fan = primitive == pt_trianglefan;
    const uint32_t index_count = index_count_for(primitive, primitive_count);

    // ---- vertex and index sources
    if (up) {
        if (!up_stride) { ++stats_.draws_skipped; return; }
        const uint32_t vertices = std::min(up_bytes / up_stride, std::max(index_count, 1u));
        const uint32_t bytes = std::max(vertices * up_stride, 1u);
        MutableBytes out;
        auto r = gpu_.allocate_transient(bytes, up_stride, false, out);
        if (!r) { ++stats_.draws_skipped; return; }
        std::memcpy(out.data(), up_vertices, std::min<uint32_t>(bytes, up_bytes));
        ++stats_.transient_copies; stats_.transient_bytes += bytes;
        d.vertex_buffer[0] = r.value; d.vertex_stride[0] = up_stride;
        d.vertex_count = vertices;
        if (fan) {   // triangle fan -> triangle list through a generated index buffer
            ++stats_.fan_conversions;
            const uint32_t triangles = primitive_count;
            const bool wide = vertices > 65535;
            const uint32_t isz = wide ? 4 : 2;
            MutableBytes iout;
            auto ir = gpu_.allocate_transient(triangles * 3 * isz, isz, true, iout);
            if (!ir) { ++stats_.draws_skipped; return; }
            for (uint32_t t = 0; t < triangles; ++t) {
                const uint32_t tri[3] = {0, t + 1, t + 2};
                for (int c = 0; c < 3; ++c) {
                    if (wide) { const uint32_t v = tri[c]; std::memcpy(iout.data() + size_t(t * 3 + c) * 4, &v, 4); }
                    else { const uint16_t v = uint16_t(tri[c]); std::memcpy(iout.data() + size_t(t * 3 + c) * 2, &v, 2); }
                }
            }
            d.index_buffer = ir.value; d.index32 = wide; d.first_index = 0; d.index_count = triangles * 3;
            d.topology = gpu::Topology::triangles;
        }
    } else {
        BufferObject* ib = buffers_.get(state_.index_buffer);
        if (!ib) { ++stats_.draws_skipped; return; }
        const bool index32 = ib->format_or_fvf == fmt_index32;
        const uint32_t isz = index32 ? 4 : 2;
        // which streams the declaration reads, and whether any must be copied
        bool any_copy = false;
        const int64_t base = base_vertex;
        struct StreamPlan { uint32_t stream; BufferObject* buffer; uint32_t buffer_id; uint32_t stride; uint32_t offset; bool copy; };
        StreamPlan plans[4];
        uint32_t plan_count = 0;
        for (uint32_t k = 0; k < decl->stream_count; ++k) {
            const uint32_t s = decl->stream_order[k];
            const StreamBinding& sb = state_.streams[s];
            BufferObject* b = buffers_.get(sb.buffer);
            if (!b || !sb.stride) { ++stats_.draws_skipped; return; }
            const bool copy = buffer_is_dynamic(*b) || (sb.offset % sb.stride) != 0 || base + int64_t(sb.offset / sb.stride) < 0;
            plans[plan_count++] = StreamPlan{s, b, sb.buffer, sb.stride, sb.offset, copy};
            any_copy |= copy;
        }
        const bool ib_dynamic = buffer_is_dynamic(*ib);
        // Indices are rewritten (made relative to the first vertex read) when a vertex stream is copied and the draw does not start at its vertex 0.
        const int64_t lo = (any_copy && (min_vertex > 0 || base < 0)) ? int64_t(min_vertex) : 0;
        const bool rewrite = lo != 0;
        const int64_t first_vertex = base + lo;            // first vertex read, relative to the start of each stream
        if (first_vertex < 0) { ++stats_.draws_skipped; return; }
        const uint32_t span_vertices = uint32_t(int64_t(min_vertex) + vertex_count - lo);
        for (uint32_t i = 0; i < plan_count; ++i) {
            const StreamPlan& p = plans[i];
            const uint32_t slot = i;   // gpu stream index: the order of the used streams (the layout's stream numbers are remapped below)
            if (p.copy) {
                const uint32_t byte_offset = p.offset + uint32_t(first_vertex) * p.stride;
                d.vertex_buffer[slot] = transient_copy(*p.buffer, byte_offset, span_vertices * p.stride, p.stride, p.buffer_id);
                d.vertex_offset[slot] = 0;
            } else {
                d.vertex_buffer[slot] = static_gpu_buffer(*p.buffer);
                d.vertex_offset[slot] = p.offset + uint32_t(first_vertex) * p.stride;
            }
            d.vertex_stride[slot] = p.stride;
            if (!d.vertex_buffer[slot]) { ++stats_.draws_skipped; return; }
        }
        d.vertex_count = span_vertices;
        d.layout = std::span<const gpu::VertexAttribute>(decl->remapped);

        const uint64_t index_bytes = uint64_t(index_count) * isz;
        const uint64_t index_start_bytes = uint64_t(start_index) * isz;
        if (index_start_bytes + index_bytes > ib->shadow.size()) { ++stats_.draws_skipped; return; }
        if (!ib_dynamic && !rewrite && !fan) {
            d.index_buffer = static_gpu_buffer(*ib);
            d.index32 = index32;
            d.first_index = start_index;
            d.index_count = index_count;
        } else {
            // copy (and convert) the range this draw reads
            const std::byte* src = ib->shadow.data() + index_start_bytes;
            const uint32_t out_count = fan ? (primitive_count * 3) : index_count;
            const bool wide = index32;
            const uint32_t out_isz = wide ? 4 : 2;
            MutableBytes iout;
            auto ir = gpu_.allocate_transient(out_count * out_isz, out_isz, true, iout);
            if (!ir) { ++stats_.draws_skipped; return; }
            auto fetch = [&](uint32_t i) -> uint32_t {
                uint32_t v;
                if (wide) std::memcpy(&v, src + size_t(i) * 4, 4); else { uint16_t w; std::memcpy(&w, src + size_t(i) * 2, 2); v = w; }
                const int64_t r = int64_t(v) - lo;
                return r < 0 ? 0u : uint32_t(r);
            };
            auto store = [&](uint32_t at, uint32_t v) {
                if (wide) std::memcpy(iout.data() + size_t(at) * 4, &v, 4); else { const uint16_t w = uint16_t(v); std::memcpy(iout.data() + size_t(at) * 2, &w, 2); }
            };
            if (fan) {
                ++stats_.fan_conversions;
                for (uint32_t t = 0; t < primitive_count; ++t) { store(t * 3, fetch(0)); store(t * 3 + 1, fetch(t + 1)); store(t * 3 + 2, fetch(t + 2)); }
                d.topology = gpu::Topology::triangles;
            } else {
                for (uint32_t i = 0; i < out_count; ++i) store(i, fetch(i));
                if (rewrite) ++stats_.index_rewrites;
            }
            ++stats_.transient_copies; stats_.transient_bytes += out_count * out_isz;
            d.index_buffer = ir.value; d.index32 = wide; d.first_index = 0; d.index_count = out_count;
            if (ib_dynamic) ib->used_since_update = true;
        }
    }
    if (up) d.layout = std::span<const gpu::VertexAttribute>(decl->flat0);

    if (options_.profile) { const uint64_t n = clock_ns(); prof_[2] += n - t_phase; t_phase = n; }
    // ---- textures
    for (uint32_t i = 0; i < 16; ++i) {
        if (!(program.pixel->sampler_mask & (1u << i))) continue;
        TextureObject* t = textures_.get(state_.textures[i]);
        if (t && t->deferred) resolve_texture(*t);   // sampled before the game filled it all: made now with what there is
        const bool cube_expected = false;
        const bool no_data = t && (!t->gpu || (!t->render_target && !(t->uploaded_levels & 1u)));
        bool stale = false;
        if (t) {
            t->used = true;
            if (t->render_target && t->written_frame != frame_ && t->stale_frame != frame_) { t->stale_frame = frame_; stale = true; ++stats_.rt_sampled_stale; }
            if (capturing_) note_texture_use(state_.textures[i], i, state_.pixel_shader, stale);
        }
        if (mark_missing_ && no_data) { d.textures[i] = checker_texture(t->cube); ++stats_.missing_texture_draws; }
        else d.textures[i] = t && t->gpu ? t->gpu : dummy_texture(t ? t->cube : cube_expected);
        if (t && t->gpu && !t->render_target && !(t->uploaded_levels & 1u) && !t->warned_empty) {   // sampled with no data at all in its top level
            t->warned_empty = true; ++stats_.sampled_before_upload;
            if (stats_.sampled_before_upload <= 20) log("texture " + std::to_string(t->width) + "x" + std::to_string(t->height) + " d3d format " + std::to_string(t->format) + " levels " + std::to_string(t->levels) + " sampled by a draw before any data was uploaded to it");
        }
        d.samplers[i] = sampler_desc(i);
        if (t && t->levels <= 1) { d.samplers[i].use_mips = false; d.samplers[i].max_mip_level = 0; }
        else if (t && d.samplers[i].max_mip_level >= t->levels) d.samplers[i].max_mip_level = uint8_t(t->levels - 1);
    }

    if (options_.profile) { const uint64_t n = clock_ns(); prof_[3] += n - t_phase; t_phase = n; }
    // ---- constants
    float vfix[8], pfix[8];
    fill_vertex_fixup(vfix, pass_attachments_);
    const bool robust_equal = ff_vertex && state_.rs[rs_zfunc] == cmp_equal;
    if (robust_equal) vfix[5] -= 1e-5f;   // see below: a fixed-function redraw cannot reproduce the depth of a shader pass bit for bit
    fill_pixel_fixup(pfix);
    // A draw with the same program, the same constants (version) and the same fix-ups as the previous one reuses what that draw collected, and tells the
    // backend so (no copy, no compare, no upload). The fixed-function constants come from many states: they are always collected.
    ConstantsKey vs_key{program.vertex, ff_vertex ? 0 : vs_version_, {}}, ps_key{program.pixel, ff_pixel ? 0 : ps_version_, {}};
    std::memcpy(vs_key.fix, vfix, sizeof vfix); std::memcpy(ps_key.fix, pfix, sizeof pfix);
    d.vertex_constants_same = !ff_vertex && vs_key == last_vs_key_;
    d.pixel_constants_same = !ff_pixel && ps_key == last_ps_key_;
    if (!d.vertex_constants_same) {
        if (ff_vertex) { fill_ff_vertex_constants(ff_constants_); collect_constants(vs_constants_scratch_, ff_constants_.data(), uint32_t(ff_constants_.size()), *program.vertex, vfix); }
        else collect_constants(vs_constants_scratch_, state_.vs_constants.data(), uint32_t(state_.vs_constants.size()), *program.vertex, vfix, state_.vs_int.data(), state_.vs_bool.data());
        last_vs_key_ = ff_vertex ? ConstantsKey{} : vs_key;
    }
    if (!d.pixel_constants_same) {
        if (ff_pixel) { fill_ff_pixel_constants(ff_constants_); collect_constants(ps_constants_scratch_, ff_constants_.data(), uint32_t(ff_constants_.size()), *program.pixel, pfix); }
        else collect_constants(ps_constants_scratch_, state_.ps_constants.data(), uint32_t(state_.ps_constants.size()), *program.pixel, pfix, state_.ps_int.data(), state_.ps_bool.data());
        last_ps_key_ = ff_pixel ? ConstantsKey{} : ps_key;
    }
    if (verify) {
        std::vector<std::byte> fresh;
        if (d.vertex_constants_same) {
            collect_constants(fresh, state_.vs_constants.data(), uint32_t(state_.vs_constants.size()), *program.vertex, vfix, state_.vs_int.data(), state_.vs_bool.data());
            if (fresh != vs_constants_scratch_ && ++stats_.verify_mismatches <= 20) log("draw cache verification: draw " + std::to_string(stats_.draws) + " reused stale vertex shader constants");
        }
        if (d.pixel_constants_same) {
            collect_constants(fresh, state_.ps_constants.data(), uint32_t(state_.ps_constants.size()), *program.pixel, pfix, state_.ps_int.data(), state_.ps_bool.data());
            if (fresh != ps_constants_scratch_ && ++stats_.verify_mismatches <= 20) log("draw cache verification: draw " + std::to_string(stats_.draws) + " reused stale pixel shader constants");
        }
    }
    d.vertex_constants = Bytes(vs_constants_scratch_.data(), vs_constants_scratch_.size());
    d.pixel_constants = Bytes(ps_constants_scratch_.data(), ps_constants_scratch_.size());

    if (options_.profile) { const uint64_t n = clock_ns(); prof_[4] += n - t_phase; t_phase = n; }
    fill_states(d);
    if (d.depth_stencil.stencil) if (SurfaceObject* z = surfaces_.get(state_.depth_stencil)) z->stencil_used = true;   // its contents matter from now on (clear())
    // D3DCMP_EQUAL redraws through the fixed-function path (the game redraws geometry with its own transform): the transform of the first pass cannot be
    // reproduced bit for bit, so the test becomes "less or equal" and the redraw is pulled a hair towards the camera.
    if (robust_equal) d.depth_stencil.depth_func = gpu::Compare::less_equal;
    d.covers_target = fills && first_draw_covers_;
    if (d.covers_target) d.copy_source = exact_copy_source(primitive, base_vertex, start_index, up_vertices, up_bytes, up_stride, d);
    if (reporting() && !pass_records_.empty()) {   // the pass table: what every draw of the pass samples, blends, tests
        PassRecord& r = pass_records_.back();
        if (d.blend.enable) ++r.blended;
        if (d.depth_stencil.depth_test || d.depth_stencil.depth_write || d.depth_stencil.stencil) ++r.depth_tested;
        for (uint32_t i = 0; i < 16; ++i) {
            if (!d.textures[i]) continue;
            const TextureObject* t = textures_.get(state_.textures[i]);
            const gpu::SamplerDesc& sd = d.samplers[i];
            static const char* filters[] = {"point", "linear", "aniso"};
            char what[200];
            std::snprintf(what, sizeof what, "s%u gpu %u %ux%u%s fmt %u levels %u: min %s mag %s mip %s%s, aniso %u", i, d.textures[i].value, t ? t->width : 0, t ? t->height : 0, t && t->cube ? " cube" : "", t ? t->format : 0, t ? t->levels : 0,
                          filters[std::min<uint32_t>(sd.min, 2)], filters[std::min<uint32_t>(sd.mag, 2)], filters[std::min<uint32_t>(sd.mip, 2)], sd.use_mips ? "" : " (top level only)", sd.max_aniso);
            ++r.samples[what];
        }
        if (r.pixel.empty()) {
            r.covers = d.covers_target;
            if (const ShaderObject* p = shaders_.get(state_.pixel_shader)) {
                uint32_t n = 0;
                for (const auto& in : p->program.code) if (in.opcode != shader::op_dcl && in.opcode != shader::op_def && in.opcode != shader::op_defi && in.opcode != shader::op_defb && in.opcode != shader::op_comment && in.opcode != shader::op_end && !in.coissue) ++n;
                r.pixel = "ps_" + std::to_string(p->program.major) + "_" + std::to_string(p->program.minor) + " " + std::to_string(n) + " instructions";
            } else r.pixel = "fixed function";
        }
    }
    if (reporting() && !pass_records_.empty() && pass_records_.back().described++ < 3) {   // the first three draws of each pass
        // the pass report: the first draw of each pass, and whether it overwrites every pixel of the target (what decides if loading the target is needed)
        char text[300];
        float box[4] = {1e30f, 1e30f, -1e30f, -1e30f};
        bool rhw = false;
        if (decl) for (const DeclElement& e : decl->elements) if (e.usage == du_positiont && e.type == dt_float4) {
            const uint8_t* base = nullptr; uint32_t stride = 0, count = 0;
            if (up_vertices) { base = up_vertices; stride = up_stride; count = up_stride ? up_bytes / up_stride : 0; }
            else if (const BufferObject* b = buffers_.get(state_.streams[e.stream].buffer)) {
                stride = state_.streams[e.stream].stride; count = vertex_count;
                const uint64_t at = uint64_t(state_.streams[e.stream].offset) + uint64_t(int64_t(base_vertex) + min_vertex) * stride;
                if (stride && at + uint64_t(count) * stride <= b->shadow.size()) base = reinterpret_cast<const uint8_t*>(b->shadow.data()) + at;
            }
            for (uint32_t v = 0; base && v < count; ++v) { float p[2]; std::memcpy(p, base + size_t(v) * stride + e.offset, 8); box[0] = std::min(box[0], p[0]); box[1] = std::min(box[1], p[1]); box[2] = std::max(box[2], p[0]); box[3] = std::max(box[3], p[1]); }
            rhw = base != nullptr;
        }
        bool kill = false;
        if (const ShaderObject* p = shaders_.get(state_.pixel_shader)) kill = shader::disassemble(p->program).find("texkill") != std::string::npos;
        std::snprintf(text, sizeof text, "first draw: prim %u x%u, blend %d (%u/%u), write %x, alpha test %u, z %d/%d, stencil %d, vp %ux%u at %u,%u, vs %u ps %u%s%s",
                      primitive, primitive_count, d.blend.enable ? 1 : 0, state_.rs[rs_srcblend], state_.rs[rs_destblend], d.blend.write_mask, state_.rs[rs_alphatestenable], d.depth_stencil.depth_test ? 1 : 0,
                      d.depth_stencil.depth_write ? 1 : 0, d.depth_stencil.stencil ? 1 : 0, state_.viewport.width, state_.viewport.height, state_.viewport.x, state_.viewport.y, state_.vertex_shader, state_.pixel_shader,
                      kill ? ", texkill" : "", rhw ? "" : ", positions after a vertex program");
        if (!pass_records_.back().first.empty()) pass_records_.back().first += std::string(1, char(10)) + "       next draw: ";
        pass_records_.back().first += text;
        { char c[120]; const Float4& f = state_.ps_constants[0]; std::snprintf(c, sizeof c, " | ps c0 %g %g %g %g", f.x, f.y, f.z, f.w); pass_records_.back().first += c; }
        // the input positions of a quad (up to 4 vertices) and the vertex program, for the effect passes (one quad each)
        if (decl && !rhw && primitive_count <= 2) for (const DeclElement& e : decl->elements) if ((e.usage == du_position || e.usage == du_texcoord) && e.usage_index == 0) {
            pass_records_.back().first += e.usage == du_position ? " | pos" : " | uv0";
            const uint8_t* base = nullptr; uint32_t stride = 0, count = 0;
            if (up_vertices) { base = up_vertices; stride = up_stride; count = up_stride ? up_bytes / up_stride : 0; }
            else if (const BufferObject* b = buffers_.get(state_.streams[e.stream].buffer)) {
                stride = state_.streams[e.stream].stride; count = vertex_count;
                const uint64_t at = uint64_t(state_.streams[e.stream].offset) + uint64_t(int64_t(base_vertex) + min_vertex) * stride;
                if (stride && at + uint64_t(count) * stride <= b->shadow.size()) base = reinterpret_cast<const uint8_t*>(b->shadow.data()) + at;
            }
            const uint32_t floats = e.type == dt_float4 ? 4 : e.type == dt_float3 ? 3 : e.type == dt_float2 ? 2 : 0;
            for (uint32_t v = 0; base && floats && v < std::min(count, 4u); ++v) {
                float p[4] = {0, 0, 0, 1}; std::memcpy(p, base + size_t(v) * stride + e.offset, floats * 4);
                std::snprintf(text, sizeof text, " | v%u %.4f %.4f %.4f %.4f", v, p[0], p[1], p[2], p[3]);
                pass_records_.back().first += text;
            }
        }
        static std::vector<uint32_t> shown_ps;
        if (const ShaderObject* p = shaders_.get(state_.pixel_shader); p && std::find(shown_ps.begin(), shown_ps.end(), state_.pixel_shader) == shown_ps.end()) {
            shown_ps.push_back(state_.pixel_shader);
            pass_records_.back().first += std::string(1, char(10)) + "PS " + std::to_string(state_.pixel_shader) + ":" + char(10) + shader::disassemble(p->program);
        }
        static std::vector<uint32_t> shown;
        if (const ShaderObject* v = shaders_.get(state_.vertex_shader); v && std::find(shown.begin(), shown.end(), state_.vertex_shader) == shown.end()) {
            shown.push_back(state_.vertex_shader);
            pass_records_.back().first += std::string(1, char(10)) + "VS " + std::to_string(state_.vertex_shader) + ":" + char(10) + shader::disassemble(v->program);
            for (uint32_t i = 0; i < 4; ++i) { char c[120]; const Float4& f = state_.vs_constants[i]; std::snprintf(c, sizeof c, "  vs c%u = %g %g %g %g%c", i, f.x, f.y, f.z, f.w, char(10)); pass_records_.back().first += c; }
        }
        if (rhw) { std::snprintf(text, sizeof text, ", rhw box %.1f,%.1f..%.1f,%.1f", box[0], box[1], box[2], box[3]); pass_records_.back().first += text; }
    }
    gpu_.draw(d);
    static const char* dump = std::getenv("NUE_MEAN_TEX");
    if (dump) {   // debugging aid: "gpu:first-last" prints the mean colour of a gpu texture after each draw in the range
        static unsigned gpu_id = 0; static unsigned long long first = 1, last = 0; static bool parsed = false;
        if (!parsed) { std::sscanf(dump, "%u:%llu-%llu", &gpu_id, &first, &last); parsed = true; }
        if (stats_.draws - 1 >= first && stats_.draws - 1 <= last) {
            end_pass();
            flush_deferred_clear();
            uint32_t w = 0, h = 0; std::vector<std::byte> bgra;
            const Status rb = gpu_.read_back(gpu::Texture{gpu_id}, w, h, bgra);
            if (rb != Status::ok) std::fprintf(stderr, "draw %llu: read_back of gpu texture %u failed (status %d)%c", (unsigned long long)(stats_.draws - 1), gpu_id, int(rb), 10);
            else if (w && h) {
                double sum[3] = {0, 0, 0};
                for (size_t i = 0; i + 3 < bgra.size(); i += 4) { sum[0] += uint8_t(bgra[i + 2]); sum[1] += uint8_t(bgra[i + 1]); sum[2] += uint8_t(bgra[i]); }
                const double n = double(w) * double(h);
                if (const char* save = std::getenv("NUE_SAVE_TEX")) {   // debugging aid: writes the texture as a 32-bit BMP to <save>_<draw>.bmp
                    char path[512]; std::snprintf(path, sizeof path, "%s_%llu.bmp", save, (unsigned long long)(stats_.draws - 1));
                    if (FILE* f = std::fopen(path, "wb")) {
                        uint8_t header[54] = {'B', 'M'}; const uint32_t size = 54 + w * h * 4; std::memcpy(header + 2, &size, 4); header[10] = 54; header[14] = 40;
                        const int32_t bw = int32_t(w), bh = -int32_t(h); std::memcpy(header + 18, &bw, 4); std::memcpy(header + 22, &bh, 4); header[26] = 1; header[28] = 32;
                        std::fwrite(header, 1, 54, f); std::fwrite(bgra.data(), 1, bgra.size(), f); std::fclose(f);
                    }
                }
                std::fprintf(stderr, "draw %llu: gpu texture %u mean rgb %.2f %.2f %.2f%c", (unsigned long long)(stats_.draws - 1), gpu_id, sum[0] / n, sum[1] / n, sum[2] / n, 10);
            }
        }
    }
    if (options_.profile) { const uint64_t n = clock_ns(); prof_[5] += n - t_phase; prof_[0] += n - t_begin; ++prof_[7]; }
}

}  // namespace nue::d3d9

namespace nue::d3d9 {
uint64_t LayerImpl::clock_ns() const { return options_.profile ? uint64_t(std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now().time_since_epoch()).count()) : 0; }
std::string LayerImpl::profile_report() const {
    char text[512];
    const double n = double(std::max<uint64_t>(prof_[7], 1));
    std::snprintf(text, sizeof text, "layer per draw (ns): total %.0f = program %.0f + sources %.0f + textures %.0f + constants %.0f + states/gpu draw %.0f (over %llu draws, %.1f%% program selections)\n", double(prof_[0]) / n, double(prof_[1]) / n,
                  double(prof_[2]) / n, double(prof_[3]) / n, double(prof_[4]) / n, double(prof_[5]) / n, (unsigned long long)prof_[7], 100.0 * double(prof_[6]) / n);
    return text;
}
}  // namespace nue::d3d9

namespace nue::d3d9 {

// ---- programs made ahead (LayerOptions::program_list) ------------------------------------------------------------------------------------------

static uint64_t program_key_of(uint64_t vs_hash, uint64_t ps_hash, uint32_t bgra, uint32_t uints, uint32_t sints, uint64_t po_key) {
    return (vs_hash * 0x9E3779B97F4A7C15ull) ^ (ps_hash + 0x7F4A7C15ull + (vs_hash << 6)) ^ (uint64_t(bgra) << 7) ^ (uint64_t(uints) * 0x2545F4914F6CDD1Dull) ^ (uint64_t(sints) * 0x9E3779B97F4A7C15ull) ^ (po_key * 0xC2B2AE3D27D4EB4Full);
}

void LayerImpl::load_program_list() {
    if (options_.program_list.empty()) return;
    FILE* f = std::fopen(options_.program_list.c_str(), "rb");
    if (!f) return;
    char line[1024];
    auto unhex = [](const char* line, const char* tag) {   // the bytes after " v:" / " p:", empty when absent or damaged
        std::string out;
        const char* p = std::strstr(line, tag);
        if (!p) return out;
        for (p += std::strlen(tag); std::isxdigit(uint8_t(p[0])) && std::isxdigit(uint8_t(p[1])); p += 2) {
            auto v = [](char c) { return c <= '9' ? c - '0' : (c | 0x20) - 'a' + 10; };
            out.push_back(char(v(p[0]) << 4 | v(p[1])));
        }
        return out;
    };
    uint32_t generated = 0;
    while (std::fgets(line, sizeof line, f)) {
        unsigned long long vs = 0, ps = 0, po_key = 0;
        unsigned bgra = 0, uints = 0, sints = 0;
        if (std::sscanf(line, "%llx %llx %x %x %x %llx", &vs, &ps, &bgra, &uints, &sints, &po_key) != 6) continue;
        const uint64_t key = program_key_of(vs, ps, bgra, uints, sints, po_key);
        if (listed_keys_.count(key)) continue;
        listed_keys_[key] = true;
        ListedProgram l{vs, ps, bgra, uints, sints, po_key, unhex(line, " v:"), unhex(line, " p:")};
        if (!l.ff_vs.empty() || !l.ff_ps.empty()) ++generated;
        listed_programs_.push_back(std::move(l));
    }
    std::fclose(f);
    log("shader program list: " + std::to_string(listed_programs_.size()) + " programs of earlier runs (" + std::to_string(generated) + " with a fixed-function half; " + options_.program_list + ")");
    // the programs whose two halves are fixed-function need no game shader: they are made now
    for (const ListedProgram& l : listed_programs_) if (!l.ff_vs.empty() && !l.ff_ps.empty()) make_listed(l);
}

// a game shader was created: the listed programs whose two shaders now exist are made
void LayerImpl::make_listed_programs(const ShaderObject& created) {
    for (const ListedProgram& l : listed_programs_) {
        if (created.vertex ? (!l.ff_vs.empty() || l.vs != created.hash) : (!l.ff_ps.empty() || l.ps != created.hash)) continue;
        make_listed(l);
    }
}

void LayerImpl::make_listed(const ListedProgram& l) {
    {
        if (programs_.count(program_key_of(l.vs, l.ps, l.bgra, l.uints, l.sints, l.po_key))) return;
        ShaderObject* vs = listed_half(true, l.vs, l.ff_vs);
        ShaderObject* ps = listed_half(false, l.ps, l.ff_ps);
        if (!vs || !ps || !vs->valid || !ps->valid) return;
        shader::TranslateOptions vo, po;
        vo.bgra_attributes = l.bgra; vo.uint_attributes = l.uints; vo.sint_attributes = l.sints;
        for (uint32_t i = 0; i < 16; ++i) po.sampler_dim[i] = (l.po_key >> i) & 1 ? 3 : 1;
        for (uint32_t i = 0; i < 8; ++i) { const uint32_t code = uint32_t(l.po_key >> (16 + 2 * i)) & 3; po.projected[i] = code == 2 ? 4 : code == 1 ? 3 : 0; }
        po.alpha_func = uint8_t((l.po_key >> 32) & 0xF);
        po.fog_mode = uint8_t((l.po_key >> 36) & 1);
        program_for(*vs, *ps, vo, po, l.po_key, true);
    }
}

}  // namespace nue::d3d9
