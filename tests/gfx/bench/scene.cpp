// A frame with the shape of a real one: Project Gotham Racing 4 in a race. Some 3400 draws in 59 views on 10 targets, 44 of them full screen copies, 725 programs. Every draw changes
// constants and brings its own vertices and indices; 7 of 10 share all the rest with the draw before. The targets are small and the meshes two triangles: the processor's work is what counts.
#include "bench.h"
#include "shaders.h"

#include <bgfx/bgfx.h>
#include <bgfx/nue_native.h>

#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#include <d3dcompiler.h>
#endif

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <random>
#include <string>
#include <vector>

#define X(result, name, arguments) extern "C" __declspec(dllexport) result name arguments;
BENCH_EXPORTS(X)
#undef X

namespace {
constexpr int kDraws = 3400, kViews = 59, kCopies = 44, kTargets = 10, kMeshes = 1200, kTextures = 300, kVertexShaders = 25, kPixelShaders = 29, kSize = 128;
constexpr uint16_t kRegisters = 256;
struct Constants { float v[4]; };

struct Bytes {
    std::vector<uint8_t> v;
    void put(uint64_t x, int n) { for (int i = 0; i < n; ++i) v.push_back(uint8_t(x >> (8 * i))); }
};
// bgfx's shader file, version 13 (src/legacy/d3d9/bgfx/shader_container.cpp writes the same)
const bgfx::Memory* container(bool pixel, const void* code, size_t size, uint16_t registers, bool vulkan) {
    Bytes b;
    b.put(pixel ? 'F' : 'V', 1); b.put('S', 1); b.put('H', 1); b.put(13, 1);
    b.put(0, 8); b.put(0, 8);
    b.put(pixel ? 5 : 1, 2);
    auto uniform = [&](const std::string& name, int type, int num, int index, int count, int dimension) {
        b.put(name.size(), 1); b.v.insert(b.v.end(), name.begin(), name.end());
        b.put(type | (pixel ? 0x10 : 0), 1); b.put(num, 1); b.put(index, 2); b.put(count, 2); b.put(0, 1); b.put(dimension, 1); b.put(0, 2);
    };
    uniform(pixel ? "u_ps" : "u_vs", 2, std::min<int>(registers, 255), 0, registers, 0);
    if (pixel) for (int s = 0; s < 4; ++s) uniform("s_tex" + std::to_string(s), 0x20, 1, vulkan ? 2 + s : s, 0, 2);
    b.put(size, 4); b.v.insert(b.v.end(), static_cast<const uint8_t*>(code), static_cast<const uint8_t*>(code) + size); b.put(0, 1);
    b.put(pixel ? 0 : 2, 1);
    if (!pixel) { b.put(0x0001, 2); b.put(0x0010, 2); }            // position, texcoord0
    b.put(registers * 16, 2);
    return bgfx::copy(b.v.data(), uint32_t(b.v.size()));
}

const char kHlsl[] = R"(
cbuffer B : register(b0) { float4 c[N]; };
struct V { float4 uv : TEXCOORD0; float4 position : SV_Position; };
#ifdef VERTEX
V main(float3 position : POSITION, float4 uv : TEXCOORD0) { V v; v.uv = uv + c[4] + VARIANT * 0.0001; v.position = float4(position.xy * c[0].xy + c[0].zw, position.z + c[1].z, 1); return v; }
#else
Texture2D t0 : register(t0); Texture2D t1 : register(t1); Texture2D t2 : register(t2); Texture2D t3 : register(t3);
SamplerState s0 : register(s0); SamplerState s1 : register(s1); SamplerState s2 : register(s2); SamplerState s3 : register(s3);
float4 main(V v) : SV_Target { return t0.Sample(s0, v.uv.xy) * c[0] + t1.Sample(s1, v.uv.xy) * c[1] + t2.Sample(s2, v.uv.xy) * c[2] + t3.Sample(s3, v.uv.xy) * c[3] + VARIANT * 0.0001; }
#endif
)";

bgfx::ShaderHandle shader(bool pixel, int variant, uint16_t registers) {
    if (bgfx::getRendererType() == bgfx::RendererType::Vulkan) {
        const uint32_t* code = pixel ? bench_frag : bench_vert;
        const size_t size = pixel ? sizeof bench_frag : sizeof bench_vert;
        std::vector<uint32_t> words(code, code + size / 4);
        words[2] = 0x7000 + variant;                               // the generator's number: another shader for bgfx, the same for the driver
        return bgfx::createShader(container(pixel, words.data(), size, registers, true));
    }
#ifdef _WIN32
    const std::string n = std::to_string(registers), v = std::to_string(variant);
    const D3D_SHADER_MACRO macros[] = { { "N", n.c_str() }, { "VARIANT", v.c_str() }, { pixel ? "PIXEL" : "VERTEX", "1" }, {} };
    ID3DBlob *code = nullptr, *errors = nullptr;
    if (FAILED(D3DCompile(kHlsl, sizeof kHlsl - 1, "bench", macros, nullptr, "main", pixel ? "ps_5_0" : "vs_5_0", 0, 0, &code, &errors))) {
        std::printf("%s\n", errors ? static_cast<const char*>(errors->GetBufferPointer()) : "D3DCompile");
        return BGFX_INVALID_HANDLE;
    }
    const auto h = bgfx::createShader(container(pixel, code->GetBufferPointer(), code->GetBufferSize(), registers, false));
    code->Release();
    return h;
#else
    return BGFX_INVALID_HANDLE;
#endif
}

struct Draw {
    uint16_t mesh, program; uint16_t vertex_registers, pixel_registers;     // registers this draw sets, from 0 on
    uint16_t textures[4]; uint32_t samplers[4];
    uint64_t state; uint32_t stencil; float bias; uint16_t scissor[4]; Constants place;
};
struct Pass { int first = 0, count = 0; int target = 0, from = -1; };        // from: a copy of that target

std::vector<Draw> s_draws;
std::vector<Pass> s_passes;
std::vector<bgfx::DynamicVertexBufferHandle> s_vertices;
std::vector<bgfx::DynamicIndexBufferHandle> s_indices;
std::vector<bgfx::ProgramHandle> s_programs;
std::vector<bgfx::TextureHandle> s_textures, s_colours;
std::vector<bgfx::FrameBufferHandle> s_targets;
bgfx::UniformHandle s_vs, s_ps, s_samplers[4];
bgfx::VertexLayout s_layouts[6];
bgfx::TextureHandle s_read;
std::vector<Constants> s_blocks[2];
struct Silent final : bgfx::CallbackI {
    void fatal(const char*, uint16_t, bgfx::Fatal::Enum, const char* text) override { std::printf("bgfx: %s\n", text); std::abort(); }
    void traceVargs(const char*, uint16_t, const char*, va_list) override {}
    void profilerBegin(const char*, uint32_t, const char*, uint16_t) override {}
    void profilerBeginLiteral(const char*, uint32_t, const char*, uint16_t) override {}
    void profilerEnd() override {}
    uint32_t cacheReadSize(uint64_t) override { return 0; }
    bool cacheRead(uint64_t, void*, uint32_t) override { return false; }
    void cacheWrite(uint64_t, const void*, uint32_t) override {}
    void screenShot(const char*, uint32_t, uint32_t, uint32_t, bgfx::TextureFormat::Enum, const void*, uint32_t, bool) override {}
    void captureBegin(uint32_t, uint32_t, uint32_t, bgfx::TextureFormat::Enum, bool) override {}
    void captureEnd() override {}
    void captureFrame(const void*, uint32_t) override {}
} s_silent;

uint64_t s_cycles = 0, s_cycles_before = 0;                                    // written by the render thread; read after a later bgfx::frame
void count_cycles(void*, const bgfx::nue::NativePassInfo*) {
#ifdef _WIN32
    ULONG64 now = 0;
    QueryThreadCycleTime(GetCurrentThread(), &now);
    s_cycles = now - s_cycles_before;
    s_cycles_before = now;
#endif
}

void make_frame() {
    std::mt19937 random(4);
    auto below = [&](uint32_t n) { return uint32_t(random() % n); };
    int left = kDraws - kCopies, scenes = kViews - kCopies;
    for (int v = 0, copies = 0; v < kViews; ++v) {
        Pass p;
        if (copies < kCopies && v % 4 != 0) { p.from = (v + 7) % kTargets; p.target = v % kTargets; ++copies; if (p.from == p.target) p.from = (p.from + 1) % kTargets; }
        else { p.target = v % kTargets; p.first = int(s_draws.size()); p.count = scenes > 1 ? std::min(left, int(kDraws / 15 / 2 + below(kDraws / 15))) : left; left -= p.count; --scenes; }
        Draw d = {};
        for (int n = 0; n < p.count; ++n) {
            const bool fresh = n == 0 || below(10) >= 7;
            if (fresh) {
                d.program = uint16_t(below(uint32_t(s_programs.size())));
                for (int t = 0; t < 4; ++t) if (n == 0 || below(3)) { d.textures[t] = uint16_t(below(kTextures)); d.samplers[t] = below(4) ? 0 : BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP; }
                static constexpr uint64_t states[] = { BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_Z | BGFX_STATE_DEPTH_TEST_LEQUAL | BGFX_STATE_CULL_CW,
                    BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A | BGFX_STATE_WRITE_Z | BGFX_STATE_DEPTH_TEST_LEQUAL, BGFX_STATE_WRITE_RGB | BGFX_STATE_DEPTH_TEST_LEQUAL | BGFX_STATE_BLEND_ALPHA,
                    BGFX_STATE_WRITE_RGB | BGFX_STATE_DEPTH_TEST_LEQUAL | BGFX_STATE_BLEND_ADD };
                if (n == 0 || below(2)) d.state = states[below(4)];
                d.stencil = below(5) ? 0 : BGFX_STENCIL_TEST_ALWAYS | BGFX_STENCIL_FUNC_REF(1 + below(3)) | BGFX_STENCIL_FUNC_RMASK(0xff) | BGFX_STENCIL_OP_FAIL_S_KEEP | BGFX_STENCIL_OP_FAIL_Z_KEEP | BGFX_STENCIL_OP_PASS_Z_REPLACE;
                d.bias = below(12) ? 0.0f : float(1 + below(3));
                if (n == 0 || !below(8)) { d.scissor[0] = uint16_t(below(8)); d.scissor[1] = uint16_t(below(8)); d.scissor[2] = d.scissor[3] = kSize - 16; }
            }
            d.mesh = uint16_t(below(kMeshes));
            d.vertex_registers = uint16_t(fresh ? 8 + below(56) : 4 + below(8));
            d.pixel_registers = uint16_t(fresh ? 4 + below(12) : below(3) ? 0 : 4);
            d.place = { 0.05f + below(100) * 0.001f, 0.05f + below(100) * 0.001f, below(1800) * 0.001f - 0.9f, below(1800) * 0.001f - 0.9f };
            s_draws.push_back(d);
        }
        s_passes.push_back(p);
    }
}

double ms(std::chrono::steady_clock::time_point since) { return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - since).count(); }

void encode(uint32_t frame) {
    for (int v = 0; v < kViews; ++v) {
        const Pass& p = s_passes[v];
        const bgfx::ViewId view = bgfx::ViewId(v);
        bgfx::setViewFrameBuffer(view, s_targets[p.target]);
        bgfx::setViewRect(view, 0, 0, kSize, kSize);
        bgfx::setViewMode(view, bgfx::ViewMode::Sequential);
        bgfx::setViewClear(view, p.from < 0 ? BGFX_CLEAR_COLOR | BGFX_CLEAR_DEPTH | BGFX_CLEAR_STENCIL : BGFX_CLEAR_NONE, 0x204060ff);
        if (p.from >= 0) {
            bgfx::TransientVertexBuffer vb;
            bgfx::allocTransientVertexBuffer(&vb, 3, s_layouts[0]);
            const float corners[3][7] = { { -1, -1, 0.5f, 0, 1, 0, 0 }, { -1, 3, 0.5f, 0, -1, 0, 0 }, { 3, -1, 0.5f, 2, 1, 0, 0 } };
            std::memcpy(vb.data, corners, sizeof corners);
            Constants whole[6] = { { 1, 1, 0, 0 } }, tint[6] = { { 0.5f, 0.5f, 0.5f, 0.5f }, { 0.2f, 0.2f, 0.2f, 0 }, { 0.2f, 0.2f, 0.2f, 0 }, { 0.1f, 0.1f, 0.1f, 0 } };
            std::copy(whole, whole + 6, s_blocks[0].begin()); std::copy(tint, tint + 6, s_blocks[1].begin());
            bgfx::setUniform(s_vs, whole, 6);
            bgfx::setUniform(s_ps, tint, 6);
            for (int t = 0; t < 4; ++t) bgfx::setTexture(uint8_t(t), s_samplers[t], t ? s_textures[t] : s_colours[p.from], BGFX_SAMPLER_UVW_CLAMP);
            bgfx::setVertexBuffer(0, &vb);
            bgfx::setState(BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A);
            bgfx::submit(view, s_programs[0]);
            continue;
        }
        for (int n = p.first; n < p.first + p.count; ++n) {
            const Draw& d = s_draws[n];
            s_blocks[0][0] = d.place;
            for (int r = 1; r < d.vertex_registers; ++r) s_blocks[0][r].v[3] = float((n * 7 + r + int(frame & 1)) & 255) / 255;     // z and the texture coordinates' x stay: the picture is the same in every frame
            bgfx::setUniform(s_vs, s_blocks[0].data(), d.vertex_registers);
            if (d.pixel_registers) {
                for (int r = 0; r < d.pixel_registers; ++r) s_blocks[1][r] = { float((n + r * 31) & 127) / 255, float((n * 3 + r * 17) & 127) / 255, float((n * 5 + r * 11) & 127) / 255, 0.25f };
                bgfx::setUniform(s_ps, s_blocks[1].data(), d.pixel_registers);
            }
            for (int t = 0; t < 4; ++t) bgfx::setTexture(uint8_t(t), s_samplers[t], s_textures[d.textures[t]], d.samplers[t]);
            if (d.stencil) bgfx::setStencil(d.stencil);
            if (d.bias != 0) bgfx::setDepthControl(int32_t(d.bias), d.bias);
            bgfx::setState(d.state);
            bgfx::setScissor(d.scissor[0], d.scissor[1], d.scissor[2], d.scissor[3]);
            bgfx::setVertexBuffer(0, s_vertices[d.mesh]);
            bgfx::setIndexBuffer(s_indices[d.mesh]);
            bgfx::submit(view, s_programs[d.program]);
        }
    }
}
uint32_t s_frame = 0;
}  // namespace

bool bench_open(const char* renderer) {
    const std::string name = renderer;
    bgfx::Init init;
    init.type = name == "vulkan" ? bgfx::RendererType::Vulkan : name == "d3d12" ? bgfx::RendererType::Direct3D12 : bgfx::RendererType::Direct3D11;
    init.fallback = false;
    init.callback = &s_silent;
    init.swapChain.width = init.swapChain.height = 0;
    init.limits.minTransientVbSize = 3 << 20;
    init.limits.minTransientIbSize = 1 << 20;
    if (!bgfx::init(init)) return false;
    std::mt19937 random(1);
    for (int n = 0; n < 6; ++n) {
        s_layouts[n].begin().add(bgfx::Attrib::Position, 3, bgfx::AttribType::Float).add(bgfx::Attrib::TexCoord0, 4, bgfx::AttribType::Float);
        if (n) s_layouts[n].add(bgfx::Attrib::Enum(bgfx::Attrib::Normal + n - 1), 4, bgfx::AttribType::Float);
        s_layouts[n].end();
    }
    for (int n = 0; n < kMeshes; ++n) {
        const bgfx::VertexLayout& l = s_layouts[n % 6];
        const int quads = 1 + int(random() % 30);
        const bgfx::Memory* v = bgfx::alloc(uint32_t(quads * 4 * l.getStride()));
        std::memset(v->data, 0, v->size);
        const bgfx::Memory* i = bgfx::alloc(uint32_t(quads * 12));
        for (int q = 0; q < quads; ++q) {
            for (int c = 0; c < 4; ++c) {
                const float x = float(c & 1), y = float(c >> 1), at[7] = { q ? 0 : x * 2 - 1, q ? 0 : y * 2 - 1, 0.5f, x, y, 0, 0 };     // one that is seen, the rest without area
                std::memcpy(v->data + (q * 4 + c) * l.getStride(), at, sizeof at);
            }
            const uint16_t six[] = { uint16_t(q * 4), uint16_t(q * 4 + 2), uint16_t(q * 4 + 1), uint16_t(q * 4 + 1), uint16_t(q * 4 + 2), uint16_t(q * 4 + 3) };
            std::memcpy(i->data + q * 12, six, sizeof six);
        }
        s_vertices.push_back(bgfx::createDynamicVertexBuffer(v, l));
        s_indices.push_back(bgfx::createDynamicIndexBuffer(i));
    }
    s_vs = bgfx::createUniform("u_vs", bgfx::UniformType::Vec4, kRegisters);
    s_ps = bgfx::createUniform("u_ps", bgfx::UniformType::Vec4, kRegisters);
    for (int n = 0; n < 4; ++n) s_samplers[n] = bgfx::createUniform(("s_tex" + std::to_string(n)).c_str(), bgfx::UniformType::Sampler);
    std::vector<bgfx::ShaderHandle> vs, ps;
    for (int n = 0; n < kVertexShaders; ++n) vs.push_back(shader(false, n, uint16_t(n % 5 == 4 ? 256 : 24 + n * 4)));
    for (int n = 0; n < kPixelShaders; ++n) ps.push_back(shader(true, n, uint16_t(16 + n)));
    for (auto v : vs) for (auto p : ps) if (!bgfx::isValid(v) || !bgfx::isValid(p)) return false; else s_programs.push_back(bgfx::createProgram(v, p));
    for (int n = 0; n < kTextures; ++n) {
        const bgfx::Memory* m = bgfx::alloc(4 * 4 * 4);
        for (uint32_t b = 0; b < m->size; ++b) m->data[b] = uint8_t(random());
        s_textures.push_back(bgfx::createTexture2D(4, 4, false, 1, bgfx::TextureFormat::RGBA8, 0, m));
    }
    const auto depth = bgfx::isTextureValid(0, false, 1, bgfx::TextureFormat::D32FS8, BGFX_TEXTURE_RT) ? bgfx::TextureFormat::D32FS8 : bgfx::TextureFormat::D24S8;
    for (int n = 0; n < kTargets; ++n) {
        bgfx::TextureHandle t[2] = { bgfx::createTexture2D(kSize, kSize, false, 1, bgfx::TextureFormat::RGBA8, BGFX_TEXTURE_RT), bgfx::createTexture2D(kSize, kSize, false, 1, depth, BGFX_TEXTURE_RT_WRITE_ONLY) };
        s_colours.push_back(t[0]);
        s_targets.push_back(bgfx::createFrameBuffer(2, t));
    }
    s_read = bgfx::createTexture2D(kSize, kSize, false, 1, bgfx::TextureFormat::RGBA8, BGFX_TEXTURE_BLIT_DST | BGFX_TEXTURE_READ_BACK);
    for (auto& b : s_blocks) b.assign(kRegisters, {});
    make_frame();
    return true;
}

void bench_frame(BenchFrame* out) {
    const auto begin = std::chrono::steady_clock::now();
    encode(s_frame++);
    out->encode_ms = ms(begin);
    bgfx::nue::scheduleNativePass(0, count_cycles, nullptr);
    const auto frame = std::chrono::steady_clock::now();
    bgfx::frame();
    const bgfx::Stats* s = bgfx::getStats();
    const double cpu = 1000.0 / double(s->cpuTimerFreq);
    out->submit_ms = double(s->cpuTimeEnd - s->cpuTimeBegin) * cpu;
    out->frame_ms = std::max(0.0, ms(frame) - double(s->waitRender) * cpu);
    out->render_mcycles = double(s_cycles) * 1e-6;
}

uint32_t bench_picture() {
    std::vector<uint8_t> pixels(kSize * kSize * 4);
    uint32_t hash = 2166136261u;
    for (int n = 0; n < kTargets; ++n) {
        encode(0);
        bgfx::TextureRegion to, from;
        to.handle = s_read; from.handle = s_colours[n];
        to.width = from.width = to.height = from.height = kSize;
        bgfx::blit(kViews, to, from);
        bgfx::frame();
        bgfx::TextureRegion region;
        region.handle = s_read; region.width = region.height = kSize;
        const uint32_t ready = bgfx::read(region, pixels.data());
        while (bgfx::frame() < ready) {}
        for (uint8_t p : pixels) hash = (hash ^ p) * 16777619u;
    }
    return hash;
}

void bench_close() { bgfx::shutdown(); }
