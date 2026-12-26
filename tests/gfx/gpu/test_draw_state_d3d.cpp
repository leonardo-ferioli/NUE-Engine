// What the Direct3D 11 renderer keeps from the draw before (docs/GFX.md "Direct3D 11 draw cost"), with the kinds of draw that test_draw_state.cpp has no shaders for: textures read by
// the vertex shader, instances, indirect draws, compute work in the middle of a view, one texture read as a cube and as an array, constants made of two uniforms. Direct3D 12, whose
// renderer keeps nothing, has to give the same picture. Windowless (NUE_GFX_OFFSCREEN), nothing is shown; skipped where there is no Direct3D.
#include "nue_test.h"

#ifdef _WIN32
#include "test_env.h"

#include <bgfx/bgfx.h>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <d3dcompiler.h>

#include <cstdlib>
#include <string>
#include <vector>

namespace {

constexpr int kCells = 10, kCell = 8, kWidth = kCells * kCell;
constexpr int kMany = 400;                                                      // draws in one view, a pixel each: more than the renderer prepares at once

const char kHlsl[] = R"(
struct V { float4 colour : COLOR0; float4 position : SV_Position; };
#if defined(CS)
RWBuffer<uint4> args : register(u0);
[numthreads(1, 1, 1)] void main() { args[0] = uint4(6, 1, 0, 0); args[1] = 0; }
#elif defined(CUBE)
TextureCube t : register(t1); SamplerState s : register(s1);
float4 main(V v) : SV_Target { return t.Sample(s, float3(1, 0, 0)); }
#elif defined(LAYER)
Texture2DArray t : register(t1); SamplerState s : register(s1);
float4 main(V v) : SV_Target { return t.Sample(s, float3(0.5, 0.5, 2)); }
#elif defined(PS)
float4 main(V v) : SV_Target { return v.colour; }
#else
cbuffer B : register(b0) { float4 place; float4 more; };
#ifdef TEXTURE
Texture2D t : register(t0); SamplerState s : register(s0);
#endif
V main(float2 position : POSITION, float4 colour : COLOR0
#ifdef INSTANCE
    , float4 instance : TEXCOORD31
#endif
) {
    V v;
    v.colour = colour;
#ifdef TEXTURE
    v.colour = t.SampleLevel(s, float2(0.5, 0.5), 0);
#endif
#ifdef INSTANCE
    position.x += instance.x; v.colour = float4(instance.yzw, 1);
#endif
#ifdef TWO
    v.colour = float4(place.z, more.xy, 1);
#endif
    v.position = float4(position * place.xy * float2(2, -2) + float2(-1, 1), 0.5, 1);
    return v;
}
#endif
)";

struct Bytes {
    std::vector<uint8_t> v;
    void put(uint64_t x, int n) { for (int i = 0; i < n; ++i) v.push_back(uint8_t(x >> (8 * i))); }
};
struct Uniform { const char* name; int type, index, count, dimension; };        // type: 0 sampler, 2 vec4; index: slot, or offset in bytes

bgfx::ShaderHandle shader(char stage, const char* variant, const std::vector<Uniform>& uniforms, uint16_t constants) {
    static const HMODULE dll = LoadLibraryA("d3dcompiler_47.dll");
    static const auto compile = dll ? reinterpret_cast<pD3DCompile>(reinterpret_cast<void*>(GetProcAddress(dll, "D3DCompile"))) : nullptr;
    if (!compile) return BGFX_INVALID_HANDLE;
    const D3D_SHADER_MACRO macros[] = {{variant, "1"}, {stage == 'F' ? "PS" : "NOT_PS", "1"}, {}};
    ID3DBlob *code = nullptr, *errors = nullptr;
    if (FAILED(compile(kHlsl, sizeof kHlsl - 1, "test", macros, nullptr, "main", stage == 'F' ? "ps_5_0" : stage == 'V' ? "vs_5_0" : "cs_5_0", 0, 0, &code, &errors))) {
        std::printf("%s\n", errors ? static_cast<const char*>(errors->GetBufferPointer()) : "D3DCompile");
        return BGFX_INVALID_HANDLE;
    }
    Bytes b;                                                                    // bgfx's shader file, version 13 (src/legacy/d3d9/bgfx/shader_container.cpp writes the same)
    b.put(uint8_t(stage), 1); b.put('S', 1); b.put('H', 1); b.put(13, 1);
    b.put(0, 8); b.put(0, 8);
    b.put(uniforms.size(), 2);
    for (const Uniform& u : uniforms) {
        const std::string name = u.name;
        b.put(name.size(), 1); b.v.insert(b.v.end(), name.begin(), name.end());
        b.put(uint64_t(u.type ? u.type : 0x20) | (stage == 'F' ? 0x10 : 0), 1); b.put(1, 1); b.put(uint64_t(u.index), 2); b.put(uint64_t(u.count), 2);
        b.put(0, 1); b.put(uint64_t(u.dimension), 1); b.put(0, 2);
    }
    const auto* bytes = static_cast<const uint8_t*>(code->GetBufferPointer());
    b.put(code->GetBufferSize(), 4); b.v.insert(b.v.end(), bytes, bytes + code->GetBufferSize()); b.put(0, 1);
    b.put(stage == 'V' ? 2 : 0, 1);
    if (stage == 'V') { b.put(0x0001, 2); b.put(0x0005, 2); }                   // position, color0
    b.put(constants, 2);
    code->Release();
    return bgfx::createShader(bgfx::copy(b.v.data(), uint32_t(b.v.size())));
}

struct Vertex { float x, y; uint32_t abgr; };
struct Colour { int r, g, b; };

// Many draws whose constants change, prepared several at a time by the Direct3D 11 renderer: some keep those of the draw before, some are left out (an empty scissor: what they set is
// not seen by the next ones), some have constants made of two uniforms. `want`: the colour of every pixel.
struct Many {
    bgfx::UniformHandle u_both = bgfx::createUniform("u_both", bgfx::UniformType::Vec4, 2);
    bgfx::FrameBufferHandle rt = bgfx::createFrameBuffer(kMany, 1, bgfx::TextureFormat::RGBA8);
    bgfx::TextureHandle dst = bgfx::createTexture2D(kMany, 1, false, 1, bgfx::TextureFormat::RGBA8, BGFX_TEXTURE_BLIT_DST | BGFX_TEXTURE_READ_BACK);
    bgfx::ProgramHandle both{bgfx::kInvalidHandle};
    bgfx::VertexBufferHandle vb{bgfx::kInvalidHandle};
    std::vector<uint8_t> pixels = std::vector<uint8_t>(size_t(kMany) * 4);
    std::vector<Colour> want = std::vector<Colour>(size_t(kMany));

    explicit Many(const bgfx::VertexLayout& layout) {
        both = bgfx::createProgram(shader('V', "TWO", {{"u_both", 2, 0, 2, 0}}, 32), shader('F', "PLAIN", {}, 0), true);
        std::vector<Vertex> v;
        for (int i = 0; i < kMany; ++i) for (const Vertex& c : {Vertex{0, 0, 0}, Vertex{1, 0, 0}, Vertex{0, 1, 0}, Vertex{1, 1, 0}}) v.push_back({float(i) + c.x, c.y, 0});
        vb = bgfx::createVertexBuffer(bgfx::copy(v.data(), uint32_t(v.size() * sizeof(Vertex))), layout);
    }

    void draw(bgfx::ViewId view, bgfx::ProgramHandle two, bgfx::UniformHandle u_place, bgfx::UniformHandle u_more, bgfx::IndexBufferHandle ib) {
        bgfx::setViewFrameBuffer(view, rt);
        bgfx::setViewRect(view, 0, 0, kMany, 1);
        bgfx::setViewMode(view, bgfx::ViewMode::Sequential);
        bgfx::setViewClear(view, BGFX_CLEAR_COLOR, 0x000000ffu);
        Colour now = {0, 0, 0};
        for (int i = 0; i < kMany; ++i) {
            const Colour mine = {i % 251, (i * 7) % 253, (i * 13) % 255};
            const float c[8] = {1.0f / kMany, 1, float(mine.r) / 255, 0, float(mine.g) / 255, float(mine.b) / 255, 0, 0};
            const bool of_two = i % 32 == 20, out = i % 16 == 9, keep = i % 16 == 5 || i % 16 == 10;
            if (of_two) { bgfx::setUniform(u_place, c); bgfx::setUniform(u_more, c + 4); }
            else if (!keep) bgfx::setUniform(u_both, c, 2);
            if (out) bgfx::setScissor(3, 0, 0, 0);
            else if (!keep && !of_two) now = mine;
            if (i % 100 == 50) bgfx::setMarker("draw");
            bgfx::setVertexBuffer(0, vb, uint32_t(i * 4), 4);
            bgfx::setIndexBuffer(ib);
            bgfx::setState(BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A);
            bgfx::submit(view, of_two ? two : both);
            want[size_t(i)] = out ? Colour{0, 0, 0} : of_two ? mine : now;
        }
    }

    void read(bgfx::ViewId view) {
        bgfx::TextureRegion to, from;
        to.init(dst);
        from.init(bgfx::getTexture(rt));
        bgfx::blit(view, to, from);
        bgfx::read(to, pixels.data());
    }

    int wrong() const {
        int n = 0;
        for (size_t i = 0; i < want.size(); ++i) n += std::abs(pixels[i * 4] - want[i].r) > 1 || std::abs(pixels[i * 4 + 1] - want[i].g) > 1 || std::abs(pixels[i * 4 + 2] - want[i].b) > 1;
        return n;
    }

    void destroy() { bgfx::destroy(u_both); bgfx::destroy(rt); bgfx::destroy(dst); bgfx::destroy(both); bgfx::destroy(vb); }
};

bool run_on(nue_renderer rend, std::vector<uint8_t>& pixels) {
    nue_gfx_desc gd;
    NUE_STRUCT_INIT(&gd);
    gd.renderer = rend;
    gd.flags = NUE_GFX_OFFSCREEN | NUE_GFX_DEBUG;
    gd.width = 64; gd.height = 64;
    nue_gfx g = nullptr;
    if (NUE_FAILED(nue_gfx_create(&gd, &g)) || !g) {
        std::printf("  %s: not available here (%s): skipped\n", nue_renderer_name(rend), nue_get_last_error_message());
        return false;
    }
    const bgfx::UniformHandle u_place = bgfx::createUniform("u_place", bgfx::UniformType::Vec4), u_more = bgfx::createUniform("u_more", bgfx::UniformType::Vec4);
    const bgfx::UniformHandle s_t0 = bgfx::createUniform("s_t0", bgfx::UniformType::Sampler), s_t1 = bgfx::createUniform("s_t1", bgfx::UniformType::Sampler);
    const Uniform place = {"u_place", 2, 0, 1, 0}, more = {"u_more", 2, 16, 1, 0};
    auto program = [&](bgfx::ShaderHandle v, bgfx::ShaderHandle f) { const auto p = bgfx::createProgram(v, f, true); CHECK(bgfx::isValid(p)); return p; };
    const auto plain   = program(shader('V', "PLAIN", {place}, 16), shader('F', "PLAIN", {}, 0));
    const auto texture = program(shader('V', "TEXTURE", {place, {"s_t0", 0, 0, 1, 2}}, 16), shader('F', "PLAIN", {}, 0));
    const auto instance = program(shader('V', "INSTANCE", {place}, 16), shader('F', "PLAIN", {}, 0));
    const auto two     = program(shader('V', "TWO", {place, more}, 32), shader('F', "PLAIN", {}, 0));
    const auto cube    = program(shader('V', "PLAIN", {place}, 16), shader('F', "CUBE", {{"s_t1", 0, 1, 1, 4}}, 0));
    const auto layer   = program(shader('V', "PLAIN", {place}, 16), shader('F', "LAYER", {{"s_t1", 0, 1, 1, 3}}, 0));
    const auto compute = bgfx::createProgram(shader('C', "CS", {}, 0), true);
    CHECK(bgfx::isValid(compute));

    const uint32_t white_texel = 0xffffffffu, green_texel = 0xff00ff00u, faces[6] = {0xff400000u, 0xff004000u, 0xff000040u, 0xff404000u, 0xff400040u, 0xff004040u};
    const auto white = bgfx::createTexture2D(1, 1, false, 1, bgfx::TextureFormat::RGBA8, 0, bgfx::copy(&white_texel, 4));
    const auto green = bgfx::createTexture2D(1, 1, false, 1, bgfx::TextureFormat::RGBA8, 0, bgfx::copy(&green_texel, 4));
    const auto six   = bgfx::createTextureCube(1, false, 1, bgfx::TextureFormat::RGBA8, 0, bgfx::copy(faces, sizeof faces));
    const auto rt    = bgfx::createFrameBuffer(kWidth, kCell, bgfx::TextureFormat::RGBA8);
    const auto dst   = bgfx::createTexture2D(kWidth, kCell, false, 1, bgfx::TextureFormat::RGBA8, BGFX_TEXTURE_BLIT_DST | BGFX_TEXTURE_READ_BACK);
    const auto indirect = bgfx::createIndirectBuffer(1);

    bgfx::VertexLayout layout, data;
    layout.begin().add(bgfx::Attrib::Position, 2, bgfx::AttribType::Float).add(bgfx::Attrib::Color0, 4, bgfx::AttribType::Uint8, true).end();
    data.begin().add(bgfx::Attrib::TexCoord7, 4, bgfx::AttribType::Float).end();
    std::vector<Vertex> v;                                                      // one red quad for each cell
    for (int c = 0; c < kCells; ++c) {
        const float x = float(c * kCell), e = x + kCell, y = float(kCell);
        const Vertex quad[4] = {{x, 0, 0xff0000ffu}, {e, 0, 0xff0000ffu}, {x, y, 0xff0000ffu}, {e, y, 0xff0000ffu}};
        v.insert(v.end(), quad, quad + 4);
    }
    const uint16_t order[6] = {0, 1, 2, 1, 3, 2};
    const float moved[3][4] = {{0, 1, 1, 1}, {2 * kCell, 0, 0, 1}, {3 * kCell, 1, 1, 0}};      // the first one is not used
    const auto vb = bgfx::createVertexBuffer(bgfx::copy(v.data(), uint32_t(v.size() * sizeof(Vertex))), layout);
    const auto ib = bgfx::createIndexBuffer(bgfx::copy(order, sizeof order));
    const auto instances = bgfx::createVertexBuffer(bgfx::copy(moved, sizeof moved), data);

    Many many(layout);
    pixels.assign(size_t(kWidth) * kCell * 4, 0);
    for (int i = 0; i < 4; ++i) {
        bgfx::setViewFrameBuffer(1, rt);
        bgfx::setViewRect(1, 0, 0, kWidth, kCell);
        bgfx::setViewMode(1, bgfx::ViewMode::Sequential);
        bgfx::setViewClear(1, BGFX_CLEAR_COLOR, 0x000000ffu);
        const float to_clip[4] = {1.0f / kWidth, 1.0f / kCell, 0.25f, 0};
        bgfx::setUniform(u_place, to_clip);
        auto mesh = [&](int cell) { bgfx::setVertexBuffer(0, vb, uint32_t(cell * 4), 4); bgfx::setIndexBuffer(ib); bgfx::setState(BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A); };
        mesh(0); bgfx::submit(1, plain);
        bgfx::setTexture(0, s_t0, white); mesh(1); bgfx::submit(1, texture);    // the vertex shader reads a texture, that of the draw before did not
        bgfx::setTexture(0, s_t0, green); mesh(2); bgfx::submit(1, plain);      // bound, but read only by the next one
        bgfx::setTexture(0, s_t0, green); mesh(2); bgfx::submit(1, texture);
        mesh(1); bgfx::setInstanceDataBuffer(instances, 1, 2); bgfx::submit(1, instance);       // cells 3 and 4, from the mesh of cell 1
        mesh(5); bgfx::submit(1, plain);                                        // the same buffer without instances
        bgfx::setBuffer(0, indirect, bgfx::Access::Write); bgfx::dispatch(1, compute);          // compute work between the draws of a view
        mesh(6); bgfx::submit(1, plain);
        bgfx::setTexture(0, s_t0, white); mesh(6); bgfx::submit(1, texture, indirect, 0, 1);    // same mesh, the draw call is made by the GPU and knows nothing of a first vertex
        bgfx::setTexture(1, s_t1, six); mesh(7); bgfx::submit(1, cube);         // face +x
        bgfx::setTexture(1, s_t1, six); mesh(8); bgfx::submit(1, layer);        // the same binding, another view of it: face +y
        const float grey[4] = {1, 0.5f, 0, 0}, last[4] = {0.5f, 0.75f, 0, 0};
        bgfx::setUniform(u_more, grey); mesh(9); bgfx::submit(1, two);
        bgfx::setUniform(u_more, last); mesh(9); bgfx::submit(1, two);          // one of two uniforms changed
        many.draw(3, two, u_place, u_more, ib);
        if (i == 3) {
            many.read(4);
            bgfx::TextureRegion to, from;
            to.init(dst);
            from.init(bgfx::getTexture(rt));
            bgfx::blit(2, to, from);
            bgfx::read(to, pixels.data());
        }
        uint32_t f = 0;
        nue_gfx_present(g, &f);
    }
    for (int i = 0; i < 8; ++i) { uint32_t f = 0; nue_gfx_present(g, &f); }

    const Colour want[kCells] = {{255, 0, 0}, {255, 255, 255}, {0, 255, 0}, {0, 0, 255}, {255, 255, 0}, {255, 0, 0}, {255, 255, 255}, {0, 0, 64}, {64, 0, 0}, {64, 128, 191}};
    std::printf("  %s:", nue_renderer_name(rend));
    bool ok = true;
    for (int c = 0; c < kCells; ++c) {
        const uint8_t* p = pixels.data() + (size_t(kCell / 2) * kWidth + size_t(c) * kCell + kCell / 2) * 4;
        std::printf(" %02x%02x%02x", p[0], p[1], p[2]);
        ok = ok && std::abs(p[0] - want[c].r) <= 1 && std::abs(p[1] - want[c].g) <= 1 && std::abs(p[2] - want[c].b) <= 1;
    }
    std::printf("; %d of %d draws with constants of their own wrong\n", many.wrong(), kMany);
    CHECK(ok);
    CHECK_EQ(many.wrong(), 0);
    many.destroy();

    for (bgfx::TextureHandle t : {white, green, six, dst}) bgfx::destroy(t);
    for (bgfx::UniformHandle u : {u_place, u_more, s_t0, s_t1}) bgfx::destroy(u);
    for (bgfx::ProgramHandle p : {plain, texture, instance, two, cube, layer, compute}) bgfx::destroy(p);
    bgfx::destroy(rt); bgfx::destroy(vb); bgfx::destroy(ib); bgfx::destroy(instances); bgfx::destroy(indirect);
    for (int i = 0; i < 2; ++i) { uint32_t f = 0; nue_gfx_present(g, &f); }
    nue_gfx_destroy(g);
    return true;
}

}  // namespace

TEST_CASE(kinds_of_draw) {
    nue_test::Engine e;
    std::vector<uint8_t> first, again, other;
    const bool d3d11 = run_on(NUE_RENDERER_D3D11, first);
    if (d3d11 && run_on(NUE_RENDERER_D3D11, again)) CHECK(first == again);      // again in the same process: nothing remembered from the first device may be used
    if (run_on(NUE_RENDERER_D3D12, other) && d3d11) CHECK(first == other);
}
#endif  // _WIN32

TEST_MAIN_BEGIN
#ifdef _WIN32
    RUN(kinds_of_draw);
#endif
TEST_MAIN_END
