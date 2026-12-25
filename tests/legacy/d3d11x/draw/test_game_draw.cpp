// Runs the shaders of a pack (pack.hpp) with made-up inputs on both renderers. Every shader of the pack gets the same treatment: constants, textures and buffers
// from a fixed sequence, a generated partner for the other stage, a small target.
//   pixel    a generated vertex shader feeds its inputs;   vertex   a generated geometry shader writes every output register into a pixel
//   pair     a vertex and a pixel shader of the pack that fit each other
//   NUE_D3D11X_GAME_DRAW=pixel|vertex|pair (all)   NUE_D3D11X_GAME_ONLY=<n>   the rest as in test_draw.cpp
#include "draw/candidate.hpp"
#include "draw/d3d11_gpu.hpp"
#include "draw/harness.hpp"
#include "pack.hpp"
#include <algorithm>
#include <bit>
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <thread>
#include <utility>
#include <d3dcompiler.h>

using namespace d3d11x_test;

namespace {
constexpr uint32_t kSize = 32;

std::vector<std::byte> compile(const std::string& hlsl, const char* entry, const char* profile) {
    ID3DBlob *code = nullptr, *errors = nullptr;
    D3DCompile(hlsl.data(), hlsl.size(), "generated", nullptr, nullptr, entry, profile, D3DCOMPILE_SKIP_VALIDATION, 0, &code, &errors);
    std::vector<std::byte> out;
    if (code) { const std::byte* p = static_cast<const std::byte*>(code->GetBufferPointer()); out.assign(p, p + code->GetBufferSize()); code->Release(); }
    if (errors) { if (out.empty()) std::printf("%s\n%s\n", static_cast<const char*>(errors->GetBufferPointer()), hlsl.c_str()); errors->Release(); }
    return out;
}

const char* type_of(const dxbc::SignatureElement& e) { return e.component_type == 1 ? "uint" : e.component_type == 2 ? "int" : "float"; }
uint32_t first_component(uint8_t mask) { return mask & 1 ? 0 : mask & 2 ? 1 : mask & 4 ? 2 : 3; }
uint32_t width_of(uint8_t mask) { uint32_t n = 0; for (uint32_t i = 0; i < 4; ++i) n += mask >> i & 1; return n; }

// The fields of a struct with the registers of a signature: holes are filled, so the compiler puts everything where the original has it.
struct Field { std::string name, text, type; uint32_t width = 0, reg = 0, first = 0; bool filler = false, position = false; };
bool fields_of(std::vector<dxbc::SignatureElement> s, std::vector<Field>& out) {
    std::erase_if(s, [](const dxbc::SignatureElement& e) { return e.reg == 0xffffffff || (e.system_value && e.system_value != 1); });   // made by the hardware, or not in a register
    std::sort(s.begin(), s.end(), [](const auto& a, const auto& b) { return a.reg != b.reg ? a.reg < b.reg : a.mask < b.mask; });
    uint32_t at = 0, n = 0;
    const auto filler = [&](uint32_t width) {
        Field f; f.name = "f" + std::to_string(n++); f.width = width; f.type = "float" + std::to_string(width); f.filler = true; f.reg = at / 4; f.first = at % 4;
        f.text = f.type + " " + f.name + " : FILLER" + std::to_string(n) + ";"; out.push_back(f); at += width;
    };
    for (const auto& e : s) {
        const uint32_t start = e.reg * 4 + first_component(e.mask);
        if (start < at) return false;
        while (at < start) filler(std::min(4 - at % 4, start - at));
        Field f;
        f.width = width_of(e.mask); f.reg = e.reg; f.first = first_component(e.mask); f.position = e.system_value == 1; f.type = type_of(e) + std::to_string(f.width);
        f.name = "f" + std::to_string(n++);
        f.text = std::string(e.component_type == 3 ? "" : "nointerpolation ") + f.type + " " + f.name + " : " + (f.position ? "SV_Position" : e.semantic + std::to_string(e.semantic_index)) + ";";
        out.push_back(f);
        at = start + f.width;
    }
    return true;
}
std::string struct_of(const char* name, const std::vector<Field>& f) { std::string s = std::string("struct ") + name + " {\n"; for (const Field& x : f) s += "  " + x.text + "\n"; return s + "};\n"; }

// ---- inputs
struct Source {
    uint32_t seed;
    uint32_t bits() { return seed = seed * 1664525u + 1013904223u, seed >> 4 ^ seed >> 17; }
    float number() { return float(bits() & 0xffff) / 65536.0f; }
};

// Which constants and structured-buffer fields a shader uses as integers. Made-up floats there would be loop counts of a thousand million, and hang the GPU.
class Integers {
public:
    explicit Integers(const dxbc::Shader& s) {
        for (const auto& i : s.instructions) if (integer(i.op)) for (size_t k = first_source(i); k < i.operands.size(); ++k) use(i.operands[k], destination_mask(i));
        for (const auto& i : s.instructions) for (const auto& o : i.operands) for (const auto& x : o.index) for (const auto& rel : x.relative) use(rel, 15);
        for (const auto& i : s.instructions) {   // through one register
            if (i.operands.empty() || i.operands[0].type != dxbc::OperandType::Temp) continue;
            const uint32_t t = i.operands[0].index[0].offset;
            for (uint32_t c = 0; c < 4; ++c) {
                if (!(i.operands[0].mask >> c & 1) || !temps_.contains({t, c})) continue;
                if (i.op == dxbc::Op::mov || i.op == dxbc::Op::movc) for (size_t k = 1; k < i.operands.size(); ++k) constant(i.operands[k], c);
                if (i.op == dxbc::Op::ld_structured && i.operands.size() == 4 && i.operands[2].type == dxbc::OperandType::Immediate32 && !i.operands[3].index.empty())
                    fields_.insert({i.operands[3].index[0].offset, i.operands[2].immediate[0] / 4 + i.operands[3].swizzle[c]});
            }
        }
    }
    bool constant_is(uint32_t slot, uint32_t word) const { return constants_.contains({slot, word}) || columns_.contains({slot, word % 4}); }
    bool field_is(uint32_t slot, uint32_t word) const { return fields_.contains({slot, word}); }
private:
    static bool integer(dxbc::Op o) {
        using O = dxbc::Op;
        const uint32_t n = uint32_t(o);
        return (n >= uint32_t(O::iadd) && n <= uint32_t(O::itof) && o != O::if_) || (n >= uint32_t(O::udiv) && n <= uint32_t(O::utof)) || o == O::switch_ || (n >= uint32_t(O::countbits) && n <= uint32_t(O::bfi)) ||
               (n >= uint32_t(O::ld_uav_typed) && n <= uint32_t(O::store_structured)) || o == O::ld || o == O::ld_ms;
    }
    static size_t first_source(const dxbc::Instruction& i) { return i.op == dxbc::Op::switch_ ? 0 : i.op == dxbc::Op::imul || i.op == dxbc::Op::umul || i.op == dxbc::Op::udiv ? 2 : 1; }
    static uint32_t destination_mask(const dxbc::Instruction& i) {
        using O = dxbc::Op;
        if (i.op == O::switch_ || i.op == O::ld || i.op == O::ld_ms || uint32_t(i.op) >= uint32_t(O::ld_uav_typed)) return 15;
        return i.operands[0].mask | (i.operands.size() > 1 && first_source(i) == 2 ? i.operands[1].mask : 0);
    }
    void constant(const dxbc::Operand& o, uint32_t c) {
        if (o.type != dxbc::OperandType::ConstantBuffer || o.index.size() < 2) return;
        if (o.index[1].relative.empty()) constants_.insert({o.index[0].offset, o.index[1].offset * 4 + o.swizzle[c]}); else columns_.insert({o.index[0].offset, o.swizzle[c]});
    }
    void use(const dxbc::Operand& o, uint32_t mask) {
        for (uint32_t c = 0; c < 4; ++c) if (mask >> c & 1) { constant(o, c); if (o.type == dxbc::OperandType::Temp && !o.index.empty()) temps_.insert({o.index[0].offset, o.swizzle[c]}); }
    }
    std::set<std::pair<uint32_t, uint32_t>> constants_, columns_, fields_, temps_;
};

struct Inputs {
    Scene s;
    Source from;
    Inputs(Device& d, uint32_t seed) : s(d), from{seed} {}

    ViewId texture(const ShaderBinding& b) {
        using D = dxbc::ResourceDim;
        ResourceDesc d;
        d.kind = b.dim == D::Texture1D || b.dim == D::Texture1DArray ? ResourceKind::Texture1D : b.dim == D::Texture3D ? ResourceKind::Texture3D : ResourceKind::Texture2D;
        const bool array = b.dim == D::Texture1DArray || b.dim == D::Texture2DArray || b.dim == D::Texture2DMSArray, cube = b.dim == D::TextureCube || b.dim == D::TextureCubeArray;
        const bool ms = b.dim == D::Texture2DMS || b.dim == D::Texture2DMSArray;
        d.width = 16; d.height = d.kind == ResourceKind::Texture1D ? 1 : 16; d.depth = d.kind == ResourceKind::Texture3D ? 8 : 1;
        d.layers = b.dim == D::TextureCubeArray ? 12 : cube ? 6 : array ? 4 : 1; d.mips = ms ? 1 : 3; d.samples = ms ? 4 : 1; d.misc = cube ? uint32_t(MiscTextureCube) : 0;
        d.format = b.comparison ? Format::R32_FLOAT : b.type == dxbc::ReturnType::Uint ? Format(3) : b.type == dxbc::ReturnType::Sint ? Format(4) : Format::R32G32B32A32_FLOAT;
        d.bind = BindShaderResource | (ms ? uint32_t(BindRenderTarget) : 0);
        const bool whole = b.type == dxbc::ReturnType::Uint || b.type == dxbc::ReturnType::Sint;
        const ResourceId r = s.dev.create_resource(d);
        if (ms) {
            s.dev.immediate().clear_color(s.dev.create_view(r, ViewKind::RenderTarget), {from.number(), from.number(), from.number(), from.number()});
        } else {
            const ResourceDesc real = *s.dev.describe(r);
            for (uint32_t i = 0; i < subresource_count(real); ++i) {
                const SubresourceLayout l = subresource_layout(real, i);
                std::vector<uint32_t> v(l.size / 4);
                // Waves that every mip shows the same way: a last-bit difference in a coordinate or a level stays small.
                for (size_t t = 0; t < v.size(); ++t) {
                    const size_t x = t / 4 % l.width, y = t / 4 / l.width % l.height, z = t / 4 / l.width / l.height, channels = d.format == Format::R32_FLOAT ? 1 : 4, c = channels == 1 ? 0 : t % 4;
                    const size_t px = channels == 1 ? t % l.width : x, py = channels == 1 ? t / l.width % l.height : y, pz = channels == 1 ? t / l.width / l.height : z;
                    const float turn = (float(px) + 0.5f) / float(l.width) + (float(py) + 0.5f) / float(l.height) * float(1 + c % 2) + (float(pz) + 0.5f) / float(l.depth) + 0.21f * float(c) + 0.13f * float(b.slot + i / real.mips);
                    v[t] = whole ? from.bits() % 4 : std::bit_cast<uint32_t>(0.5f + 0.4f * std::sin(6.2831853f * turn));
                }
                s.dev.immediate().update(r, i, nullptr, data_of(v, l.row_pitch, l.slice_pitch));
            }
        }
        ViewDesc v;   // the shape the shader declares, also when the texture has one layer
        static constexpr ViewDim dims[] = {ViewDim::Texture2D, ViewDim::Buffer, ViewDim::Texture1D, ViewDim::Texture2D, ViewDim::Texture2DMS, ViewDim::Texture3D, ViewDim::Cube, ViewDim::Texture1DArray, ViewDim::Texture2DArray, ViewDim::Texture2DMSArray, ViewDim::CubeArray};
        v.dim = dims[size_t(b.dim)];
        return s.dev.create_view(r, v);
    }
    ViewId buffer(const ShaderBinding& b, const Integers& ints) {
        const bool typed = b.kind == BindingKind::TexelBuffer, raw = b.dim == dxbc::ResourceDim::RawBuffer;
        const uint32_t stride = b.size ? b.size : 16, count = 64;
        std::vector<uint32_t> v(stride * count / 4);
        for (size_t i = 0; i < v.size(); ++i) {
            const bool whole = b.type == dxbc::ReturnType::Uint || b.type == dxbc::ReturnType::Sint || raw || (!typed && ints.field_is(b.slot, uint32_t(i % (stride / 4))));
            v[i] = whole ? from.bits() % 4 : std::bit_cast<uint32_t>(from.number());
        }
        const ResourceId r = s.buffer(uint32_t(v.size() * 4), BindShaderResource, Usage::Default, typed ? 0 : raw ? uint32_t(MiscRawViews) : uint32_t(MiscStructured), typed || raw ? 0 : stride);
        s.dev.immediate().update(r, 0, nullptr, data_of(v));
        ViewDesc d;
        d.dim = ViewDim::Buffer; d.flags = raw ? uint32_t(ViewRaw) : 0;
        if (typed) d.format = b.type == dxbc::ReturnType::Uint ? Format(3) : b.type == dxbc::ReturnType::Sint ? Format(4) : Format::R32G32B32A32_FLOAT;
        return s.dev.create_view(r, d);
    }
    // identity: the constants look like rows of identity matrices with a little noise, so that a vertex shader of a game keeps its triangles on the screen.
    void bind(ShaderId id, const dxbc::Shader& parsed, Stage stage, bool identity = false) {
        const Integers ints(parsed);
        Context& c = s.dev.immediate();
        for (const ShaderBinding& b : s.dev.describe(id)->bindings) {
            switch (b.kind) {
                case BindingKind::ConstantBuffer: case BindingKind::ConstantBufferStorage: {
                    std::vector<float> v((b.size + 15) / 16 * 4);
                    for (size_t i = 0; i < v.size(); ++i) v[i] = identity ? (i / 4 % 4 == i % 4 ? 1.0f : 0.0f) + 0.02f * from.number() : from.number();
                    for (size_t i = 0; i < v.size(); ++i) if (ints.constant_is(b.slot, uint32_t(i))) v[i] = std::bit_cast<float>(from.bits() % 4);
                    const ResourceId r = s.buffer(uint32_t(v.size() * 4), BindConstantBuffer);
                    c.update(r, 0, nullptr, data_of(v));
                    const ConstantRange range{r};
                    c.set_constant_buffers(stage, b.slot, {&range, 1});
                    break;
                }
                case BindingKind::Texture: { const ViewId v = texture(b); CHECK(bool(v)); c.set_shader_resources(stage, b.slot, {&v, 1}); break; }
                case BindingKind::TexelBuffer: case BindingKind::StorageRead: { const ViewId v = buffer(b, ints); CHECK(bool(v)); c.set_shader_resources(stage, b.slot, {&v, 1}); break; }
                case BindingKind::Sampler: {
                    SamplerDesc d;
                    d.filter = b.comparison ? 0x95 : 0x15; d.comparison = Comparison::LessEqual; d.address_u = d.address_v = d.address_w = 1;
                    const SamplerId v = s.dev.create_sampler(d);
                    c.set_samplers(stage, b.slot, {&v, 1});
                    break;
                }
                default: break;
            }
        }
    }
    void vertices(const dxbc::Shader& vs, std::span<const std::byte> code, uint32_t count, bool on_screen) {
        std::vector<InputElement> e;
        std::vector<uint32_t> v;
        uint32_t stride = 0;
        for (const auto& i : vs.inputs) if (!i.system_value) { e.push_back({i.semantic, i.semantic_index, i.component_type == 1 ? Format(3) : i.component_type == 2 ? Format(4) : Format::R32G32B32A32_FLOAT, 0, stride}); stride += 16; }
        for (uint32_t n = 0; n < count; ++n) {
            for (const auto& x : e) for (uint32_t k = 0; k < 4; ++k) {
                float f = from.number();
                if (on_screen && x.semantic.starts_with("POSITION")) f = k == 0 ? (n % 3 == 1 ? 2.5f : -0.9f) : k == 1 ? (n % 3 == 2 ? 2.5f : -0.9f) : k == 2 ? 0.5f : 1.0f;
                v.push_back(x.format == Format::R32G32B32A32_FLOAT ? std::bit_cast<uint32_t>(f) : from.bits() % 4);
            }
        }
        Context& c = s.dev.immediate();
        if (e.empty()) return;
        const LayoutId l = s.dev.create_layout(e, code);
        CHECK(bool(l));
        const ResourceId r = s.buffer(uint32_t(v.size() * 4), BindVertexBuffer);
        c.update(r, 0, nullptr, data_of(v));
        const VertexBuffer b{r, stride, 0};
        c.set_input_layout(l); c.set_vertex_buffers(0, {&b, 1});
    }
    Images draw(uint32_t vertices, uint32_t outputs, bool depth, Topology topology, uint32_t w, uint32_t h) {
        Context& c = s.dev.immediate();
        std::vector<ViewId> targets;
        std::vector<ResourceId> images;
        for (uint32_t i = 0; i < 8; ++i) {
            if (!(outputs >> i)) break;
            images.push_back(s.texture(w, h, Format::R32G32B32A32_FLOAT, BindRenderTarget));
            targets.push_back(s.dev.create_view(images.back(), ViewKind::RenderTarget));
            c.clear_color(targets.back(), {-7, -7, -7, -7});
        }
        const ResourceId z = s.texture(w, h, Format::R32_TYPELESS, BindDepthStencil);
        ViewDesc zd; zd.kind = ViewKind::DepthStencil; zd.format = Format::D32_FLOAT;
        const ViewId zv = s.dev.create_view(z, zd);
        c.clear_depth(zv, ClearDepth, 0.25f, 0);
        c.set_render_targets(targets, zv);
        DepthDesc always; always.comparison = Comparison::Always;
        c.set_depth(s.dev.create_depth(always), 0);
        RasterDesc r; r.cull = 1;
        c.set_raster(s.dev.create_raster(r));
        const Viewport port{0, 0, float(w), float(h), 0, 1};
        c.set_viewports({&port, 1}); c.set_topology(topology);
        c.draw({vertices});
        Images out;
        for (size_t i = 0; i < images.size(); ++i) if (outputs >> i & 1) out.push_back(read_texture(s.dev, images[i], ("target " + std::to_string(i)).c_str()));
        if (depth) out.push_back(read_texture(s.dev, z, "depth"));
        return out;
    }
};

bool has(const dxbc::Shader& s, std::initializer_list<dxbc::Op> ops) { return std::any_of(s.instructions.begin(), s.instructions.end(), [&](const auto& i) { return std::find(ops.begin(), ops.end(), i.op) != ops.end(); }); }

struct Item { std::span<const std::byte> code; dxbc::Shader parsed; };

// Null: this shader does not fit the test.
using Case = std::function<Images(Device&)>;

Case pixel_case(const Item& ps, uint32_t seed) {
    std::vector<Field> f;
    if (!fields_of(ps.parsed.inputs, f)) return {};
    std::string body;
    bool position = false;
    uint32_t k = 0;
    for (const Field& x : f) {
        if (x.position) { body += "  o." + x.name + " = float4(c, 0.5, 1);\n"; position = true; continue; }
        const char* t[4] = {"c.x * 0.4 + 0.5", "c.y * 0.4 + 0.5", "0.6 - c.x * 0.2", "1"};
        std::string v;
        for (uint32_t i = 0; i < x.width; ++i) v += std::string(i ? ", " : "") + "(" + t[(i + k) % 4] + ") * " + std::to_string(1.0 + 0.1 * (k % 5));
        body += "  o." + x.name + " = " + x.type + "(" + v + ");\n";
        ++k;
    }
    std::string hlsl = struct_of("V", f);
    if (!position) { hlsl.insert(hlsl.rfind("};"), "  float4 pos : SV_Position;\n"); body += "  o.pos = float4(c, 0.5, 1);\n"; }
    hlsl += "V main(uint id : SV_VertexID) {\n  V o;\n  float2 c = float2(id == 1 ? 3 : -1, id == 2 ? 3 : -1);\n" + body + "  return o;\n}\n";
    const std::vector<std::byte> vs = compile(hlsl, "main", "vs_5_0");
    if (vs.empty()) return {};
    return [vs, &ps, seed](Device& d) -> Images {
        Inputs in(d, seed);
        const ShaderId v = d.create_shader(vs), p = d.create_shader(ps.code);
        if (!v || !p) return {};
        d.immediate().set_shader(Stage::Vertex, v); d.immediate().set_shader(Stage::Pixel, p);
        in.bind(p, ps.parsed, Stage::Pixel);
        const TranslatedShader& t = *d.describe(p);
        return in.draw(3, t.color_outputs, t.writes_depth, Topology::TriangleList, kSize, kSize);
    };
}

Case vertex_case(const Item& vs, uint32_t seed) {
    std::vector<Field> f;
    if (!fields_of(vs.parsed.outputs, f) || f.empty()) return {};
    uint32_t registers = 0;
    for (const Field& x : f) registers = std::max(registers, x.reg + 1);
    std::string gs = struct_of("V", f) + "struct G { float4 p : SV_Position; float4 v : COLOR; };\n[maxvertexcount(" + std::to_string(registers) + ")]\nvoid main(point V i[1], uint id : SV_PrimitiveID, inout PointStream<G> s) {\n  float4 r[" +
                     std::to_string(registers) + "];\n";
    for (uint32_t n = 0; n < registers; ++n) gs += "  r[" + std::to_string(n) + "] = 0;\n";
    const auto unwritten = [&](uint32_t reg, uint32_t c) { return std::any_of(vs.parsed.outputs.begin(), vs.parsed.outputs.end(), [&](const auto& o) { return o.reg == reg && (o.used_mask >> c & 1); }); };
    for (const Field& x : f) if (!x.filler) for (uint32_t c = 0; c < x.width; ++c) if (!unwritten(x.reg, x.first + c)) gs += "  r[" + std::to_string(x.reg) + "]." + "xyzw"[x.first + c] + " = i[0]." + x.name + "." + "xyzw"[c] + ";\n";
    for (uint32_t n = 0; n < registers; ++n) gs += "  { G g; g.p = float4((id + 0.5) / 16 - 1, " + std::to_string(1 - (n + 0.5) / 16) + ", 0.5, 1); g.v = r[" + std::to_string(n) + "]; s.Append(g); }\n";
    gs += "}\n";
    const std::vector<std::byte> g = compile(gs, "main", "gs_5_0"), p = compile("float4 main(float4 p : SV_Position, float4 v : COLOR) : SV_Target { return v; }", "main", "ps_5_0");
    if (g.empty()) return {};
    return [g, p, &vs, seed](Device& d) -> Images {
        Inputs in(d, seed);
        const ShaderId a = d.create_shader(vs.code), b = d.create_shader(g), c = d.create_shader(p);
        if (!a || !b || !c) return {};
        Context& x = d.immediate();
        x.set_shader(Stage::Vertex, a); x.set_shader(Stage::Geometry, b); x.set_shader(Stage::Pixel, c);
        in.bind(a, vs.parsed, Stage::Vertex); in.vertices(vs.parsed, vs.code, 32, false);
        return in.draw(32, 1, false, Topology::PointList, kSize, kSize);
    };
}

bool fits(const dxbc::Shader& vs, const dxbc::Shader& ps) {
    for (const auto& i : ps.inputs) {
        if (i.system_value && i.system_value != 1) continue;
        if (std::none_of(vs.outputs.begin(), vs.outputs.end(), [&](const auto& o) { return o.reg == i.reg && o.semantic == i.semantic && o.semantic_index == i.semantic_index && (o.mask & i.mask) == i.mask && o.component_type == i.component_type; })) return false;
    }
    return true;
}
Case pair_case(const Item& vs, const Item& ps, uint32_t seed) {
    return [&vs, &ps, seed](Device& d) -> Images {
        Inputs in(d, seed);
        const ShaderId a = d.create_shader(vs.code), p = d.create_shader(ps.code);
        if (!a || !p) return {};
        d.immediate().set_shader(Stage::Vertex, a); d.immediate().set_shader(Stage::Pixel, p);
        in.bind(a, vs.parsed, Stage::Vertex, true); in.bind(p, ps.parsed, Stage::Pixel); in.vertices(vs.parsed, vs.code, 3, true);
        const TranslatedShader& t = *d.describe(p);
        return in.draw(3, t.color_outputs, t.writes_depth, Topology::TriangleList, 128, 128);
    };
}

// A shader that does not end is found on WARP, where it only costs a thread: the program stops and says which one it was. The GPU never sees it.
class Watchdog {
public:
    Watchdog() : thread_([this] {
        std::unique_lock lock(mutex_);
        for (uint64_t seen = 0; !stop_;) {
            if (changed_.wait_for(lock, std::chrono::seconds(8), [&] { return stop_ || turn_ != seen; })) { seen = turn_; continue; }
            if (busy_) { std::printf("%s does not end; look at it with NUE_D3D11X_GAME_ONLY\n", name_.c_str()); std::_Exit(3); }
        }
    }) {}
    ~Watchdog() { { std::lock_guard lock(mutex_); stop_ = true; } changed_.notify_all(); thread_.join(); }
    void set(const std::string& name, bool busy) { { std::lock_guard lock(mutex_); name_ = name; busy_ = busy; ++turn_; } changed_.notify_all(); }
private:
    std::mutex mutex_;
    std::condition_variable changed_;
    std::string name_;
    bool busy_ = false, stop_ = false;
    uint64_t turn_ = 0;
    std::thread thread_;
};

size_t covered(const Images& i) {
    size_t n = 0;
    if (i.empty() || i[0].name == "depth") return 0;
    for (size_t k = 0; k + 16 <= i[0].bytes.size(); k += 16) { float f[4]; std::memcpy(f, &i[0].bytes[k], 16); n += f[0] != -7 || f[1] != -7 || f[2] != -7; }
    return n;
}
}  // namespace

int main() {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    Pack pack;
    if (!pack.load()) { std::printf("skipped: NUE_D3D11X_SHADER_PACK does not name a pack\n"); return 77; }
    std::string why;
    const char* r = std::getenv("NUE_D3D11X_REFERENCE");
    const auto reference = create_d3d11_gpu(r && !std::strcmp(r, "warp"), &why);
    Candidate candidate;
    if (!reference || !candidate.open(&why)) { std::printf("skipped: %s\n", why.c_str()); return 77; }
    std::vector<Item> vs, ps;
    for (const auto& code : pack.shaders) {
        Item i{code, {}};
        if (!dxbc::parse(code, i.parsed).ok) continue;
        if (i.parsed.kind == dxbc::ShaderKind::Vertex) vs.push_back(std::move(i)); else if (i.parsed.kind == dxbc::ShaderKind::Pixel) ps.push_back(std::move(i));
    }
    const char *what = std::getenv("NUE_D3D11X_GAME_DRAW"), *only = std::getenv("NUE_D3D11X_GAME_ONLY");
    std::string error;
    const auto log = [&](const std::string& s) { if (s.find("warning") == std::string::npos) error = s; };
    struct Total { size_t skipped = 0, run = 0, exact = 0, close = 0, bad = 0, failed = 0, blank = 0, outvoted = 0; } total;
    std::map<std::string, size_t> errors;
    std::unique_ptr<Gpu> software;
    Images voter;   // what WARP drew
    Watchdog watchdog;
    const auto ends = [&](const Case& c, const std::string& name) {   // tried on the CPU first
        if (!software) software = create_d3d11_gpu(true, nullptr);
        watchdog.set(name, true);
        { Device x(*software); voter = c(x); }
        watchdog.set(name, false);
        if (d3d11_lost(*software)) { software.reset(); ++errors["does not end in time on WARP: not given to the GPU"]; ++total.skipped; return false; }
        return true;
    };
    const auto run = [&](const Case& c, const std::string& name, bool verbose) {
        if (!c) { ++total.skipped; ++errors["no partner could be made"]; return; }
        if (!ends(c, name)) return;
        error.clear();
        Images a, b;
        { Device x(*reference, {log}); a = c(x); }
        if (a.empty()) { ++total.skipped; ++errors["reference: " + error]; return; }
        error.clear();
        { Device y(candidate.fresh(log), {log}); b = c(y); candidate.done(); }
        ++total.run;
        if (b.size() != a.size()) { ++total.failed; ++errors[error]; std::printf("  %s: %s\n", name.c_str(), error.c_str()); return; }
        total.blank += covered(a) == 0;
        size_t values = 0, different = 0;
        double worst = 0;
        const auto measure = [&] {
            values = different = 0; worst = 0;
            for (size_t i = 0; i < a.size(); ++i) { const Difference d = compare(a[i], b[i], 1.0); values += d.values; different += d.different; worst = std::max(worst, d.worst); }
            return different * 200 <= values;   // up to half a percent of the values may be off by more than 1/255: discontinuities
        };
        bool good = measure();
        if (!good && candidate.strict()) {   // The driver of Direct3D 11 sometimes loses primitives under load: Microsoft's own renderer has the casting vote.
            const Images driver = std::exchange(a, voter);
            if (measure()) { ++total.outvoted; std::printf("  %s: the driver stands alone, %zu pixels covered against %zu\n", name.c_str(), covered(driver), covered(a)); good = true; }
            else { a = driver; good = measure(); }
        }
        ++(worst < 0.01 ? total.exact : good ? total.close : total.bad);
        if (!good || verbose) std::printf("  %s: %zu of %zu values differ, worst %.3g, %zu pixels covered\n", name.c_str(), different, values, worst, covered(a));
        if (const char* folder = std::getenv("NUE_D3D11X_DUMP"); folder && (!good || verbose)) for (size_t i = 0; i < a.size(); ++i) for (const auto* x : {&a[i], &b[i]}) {
            std::ofstream f(std::string(folder) + "/" + name + (x == &a[i] ? "_reference_" : "_ours_") + std::to_string(i) + ".bin", std::ios::binary);
            f.write(reinterpret_cast<const char*>(x->bytes.data()), std::streamsize(x->bytes.size()));
        }
    };
    const auto wanted = [&](const char* w, size_t n) { return (!what || !std::strcmp(what, w)) && (!only || size_t(std::atoi(only)) == n); };
    const auto report = [&](const char* w) {
        std::printf("%s: %zu run (%zu skipped): %zu the same, %zu close, %zu different, %zu refused; %zu drew nothing, %zu decided by WARP\n", w, total.run, total.skipped, total.exact, total.close, total.bad, total.failed, total.blank, total.outvoted);
        for (const auto& [e, n] : errors) std::printf("    %zu x %s\n", n, e.c_str());
        CHECK(!total.failed); if (candidate.strict()) CHECK(total.bad * 100 <= total.run);
        total = {}; errors.clear();
    };
    std::printf("%s against Direct3D 11: %zu vertex and %zu pixel shaders\n", candidate.name(), vs.size(), ps.size());
    if (!what || !std::strcmp(what, "pixel")) { for (size_t i = 0; i < ps.size(); ++i) if (wanted("pixel", i)) run(pixel_case(ps[i], uint32_t(i + 1)), "pixel " + std::to_string(i), only != nullptr); report("pixel shaders"); }
    if (!what || !std::strcmp(what, "vertex")) { for (size_t i = 0; i < vs.size(); ++i) if (wanted("vertex", i)) run(vertex_case(vs[i], uint32_t(i + 1)), "vertex " + std::to_string(i), only != nullptr); report("vertex shaders"); }
    if (!what || !std::strcmp(what, "pair")) {
        size_t pairs = 0;
        for (size_t p = 0; p < ps.size() && pairs < 10; ++p) {
            if (!wanted("pair", p) || ps[p].parsed.inputs.size() < 2) continue;
            for (size_t v = 0, tried = 0; v < vs.size() && tried < 6; ++v) {
                if (!fits(vs[v].parsed, ps[p].parsed)) continue;
                ++tried;
                const Case c = pair_case(vs[v], ps[p], uint32_t(p + 1));
                if (!ends(c, "pair " + std::to_string(v) + "+" + std::to_string(p))) continue;
                Images probe;
                { Device x(*reference, {log}); probe = c(x); }
                if (covered(probe) < 128 * 128 / 10) continue;
                run(c, "pair " + std::to_string(v) + "+" + std::to_string(p), true);
                ++pairs;
                break;
            }
        }
        report("pairs");
        CHECK(pairs > 0 || only);
    }
    candidate.close();
    std::printf("%d checks, %d failures\n", nue_test::checks(), nue_test::failures());
    return nue_test::failures() ? 1 : 0;
}
