// What the nue::d3d tests share: bgfx without a window on Vulkan, with the validation layer when the machine has it (VK_LAYER_PATH), small makers, and reading pixels back.
// Every test program runs its cases once for each setup of D3D_TEST_MAIN: as the GPU is, and with features turned off that a smaller GPU lacks; the last one has no optional feature and the smallest limits that Vulkan allows. No GPU: skipped, exit code 0.
#pragma once
#include "nue_test.h"

#include <bgfx/bgfx.h>
#include <bgfx/nue_d3d.h>

#include <cmath>
#include <cstdarg>
#include <initializer_list>
#include <string>
#include <vector>

#include "shaders.h"

namespace d3d = bgfx::nue::d3d;
using d3d::BindingType;
using d3d::BufferUse;
using d3d::Dim;
using d3d::Feature;
using d3d::Format;
using d3d::Numeric;
using d3d::Stage;
using d3d::TextureFlag;
using d3d::ViewKind;

namespace d3d_test {

struct Callback : bgfx::CallbackI {
    void fatal(const char* file, uint16_t line, bgfx::Fatal::Enum, const char* text) override { std::printf("  FATAL %s:%d: %s\n", file, line, text); std::abort(); }
    void traceVargs(const char*, uint16_t, const char* format, va_list args) override {
        char text[4096];
        std::vsnprintf(text, sizeof(text), format, args);
        if (std::strstr(text, "nue::d3d:") && !quiet) std::printf("  %s", text);
        if (std::strstr(text, "nue::d3d:")) ++messages;
    }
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
    bool quiet = false;     // a case that provokes messages
    int messages = 0;
};
inline Callback& callback() { static Callback c; return c; }

struct Setup { const char* name; uint32_t disable; bool robust; bool minimum; };

inline bool start(const Setup& setup) {
    d3d::Options options;
    options.validation = true;
    options.robustBuffers = setup.robust;
    options.disableFeatures = setup.disable;
    options.minimumLimits = setup.minimum;
    d3d::setOptions(options);
    bgfx::renderFrame();                        // bgfx renders on this thread: no surprises in the order of things
    bgfx::Init init;
    init.type = bgfx::RendererType::Vulkan;
    init.fallback = false;
    init.swapChain.width = 0;                   // without a window there is no back buffer
    init.swapChain.height = 0;
    init.callback = &callback();
    if (!bgfx::init(init)) return false;
    if (d3d::getCaps().supported) return true;
    std::printf("  not supported: %s\n", d3d::getCaps().reason);
    bgfx::shutdown();
    return false;
}

// Objects that go away with the scope.
template <class T> struct Own {
    T* p = nullptr;
    Own(T* q = nullptr) : p(q) {}
    Own(Own&& o) noexcept : p(o.p) { o.p = nullptr; }
    Own& operator=(Own&& o) noexcept { std::swap(p, o.p); return *this; }
    ~Own() { if (p) d3d::destroy(p); }
    operator T*() const { return p; }
};
using Buffer = Own<d3d::Buffer>;
using Texture = Own<d3d::Texture>;
using View = Own<d3d::View>;
using Sampler = Own<d3d::Sampler>;
using Shader = Own<d3d::Shader>;
using Layout = Own<d3d::InputLayout>;
using List = Own<d3d::CommandList>;
using Query = Own<d3d::Query>;

inline d3d::Binding bind(BindingType::Enum type, uint8_t slot, uint32_t binding, uint32_t set = 0, Dim::Enum dim = Dim::Tex2D, Numeric::Enum numeric = Numeric::Float, uint8_t count = 1) {
    d3d::Binding b;
    b.type = type; b.slot = slot; b.count = count; b.dim = dim; b.numeric = numeric; b.set = set; b.binding = binding;
    return b;
}
inline d3d::Shader* shader(Stage::Enum stage, const uint32_t* code, size_t size, const std::vector<d3d::Binding>& table, const char* name, const char** error = nullptr) {
    d3d::ShaderDesc sd;
    sd.stage = stage; sd.code = code; sd.codeSize = uint32_t(size); sd.bindings = table.data(); sd.numBindings = uint32_t(table.size()); sd.name = name;
    return d3d::createShader(sd, error);
}
#define SHADER(stage, code, ...) d3d_test::shader(Stage::stage, code, sizeof(code), std::vector<d3d::Binding> __VA_ARGS__, #code)

inline d3d::Buffer* buffer(uint32_t size, uint32_t use, const void* data = nullptr, d3d::Memory::Enum memory = d3d::Memory::Gpu) {
    d3d::BufferDesc bd;
    bd.size = size; bd.use = use; bd.data = data; bd.memory = memory;
    return d3d::createBuffer(bd);
}
template <class T> d3d::Buffer* buffer_of(const std::vector<T>& v, uint32_t use) { return buffer(uint32_t(v.size() * sizeof(T)), use, v.data()); }

inline d3d::TextureDesc desc2d(Format::Enum format, uint32_t w, uint32_t h, uint32_t flags = TextureFlag::Sampled, uint32_t mips = 1, uint32_t layers = 1, uint32_t samples = 1) {
    d3d::TextureDesc td;
    td.format = format; td.width = w; td.height = h; td.flags = flags; td.mips = mips; td.layers = layers; td.samples = samples;
    return td;
}
inline d3d::Texture* target(Format::Enum format, uint32_t w, uint32_t h, uint32_t layers = 1, uint32_t samples = 1, uint32_t more = 0) {
    const bool depth = d3d::getFormatInfo(format).depth;
    return d3d::createTexture(desc2d(format, w, h, TextureFlag::Sampled | (depth ? TextureFlag::DepthTarget : TextureFlag::ColorTarget) | more, 1, layers, samples));
}
inline d3d::Texture* texture_with(Format::Enum format, uint32_t w, uint32_t h, const void* data, uint32_t flags = TextureFlag::Sampled) {
    d3d::TextureDesc td = desc2d(format, w, h, flags);
    d3d::SubresourceData sd = {data, w * d3d::getFormatInfo(format).blockBytes, 0};
    td.data = &sd;
    return d3d::createTexture(td);
}
inline d3d::View* view(d3d::Texture* t, ViewKind::Enum kind, Dim::Enum dim = Dim::Tex2D) {
    d3d::ViewDesc vd;
    vd.kind = kind; vd.dim = dim;
    return d3d::createView(t, vd);
}
inline d3d::View* view(d3d::Buffer* b, ViewKind::Enum kind, Format::Enum format = Format::Unknown, uint32_t offset = 0, uint32_t size = d3d::kWholeSize) {
    d3d::ViewDesc vd;
    vd.kind = kind; vd.dim = Dim::Buffer; vd.format = format; vd.offset = offset; vd.size = size;
    return d3d::createView(b, vd);
}

// Constants of one draw, from the list's own memory.
inline void constants(d3d::CommandList* l, Stage::Enum stage, uint32_t slot, const void* data, uint32_t size) {
    d3d::Transient t = d3d::allocTransient(l, size, d3d::getCaps().constantBufferAlign);
    CHECK(t.data != nullptr);
    std::memcpy(t.data, data, size);
    d3d::setConstantBuffer(l, stage, slot, t.buffer, t.offset, size);
}
struct Vec4 { float x, y, z, w; bool operator==(const Vec4& o) const { return x == o.x && y == o.y && z == o.z && w == o.w; } };
struct IVec4 { int32_t x, y, z, w; };
struct UVec4 { uint32_t x, y, z, w; };

inline bool run(d3d::CommandList* l) { d3d::end(l); return d3d::wait(d3d::submit(l)); }

inline std::vector<uint8_t> read_bytes(d3d::Texture* t, uint32_t sub = 0, uint32_t aspect = 0) {
    d3d::TextureDesc td;
    d3d::getDesc(t, &td);
    const d3d::FormatInfo fi = d3d::getFormatInfo(td.format);
    const uint32_t mip = sub % td.mips;
    auto at = [&](uint32_t v) { v >>= mip; return v ? v : 1u; };
    const uint32_t bytes = aspect & d3d::ClearFlag::Stencil ? 1 : fi.blockBytes;
    const uint32_t row = (at(td.width) + fi.blockWidth - 1) / fi.blockWidth * bytes, rows = (at(td.height) + fi.blockHeight - 1) / fi.blockHeight;
    const uint32_t size = row * rows * at(td.depth);
    Buffer b(buffer(size, 0, nullptr, d3d::Memory::Readback));
    List l(d3d::createCommandList("read"));
    d3d::begin(l);
    d3d::copyTextureToBuffer(l, b, 0, row, row * rows, t, sub, nullptr, aspect);
    CHECK(run(l));
    const uint8_t* p = static_cast<const uint8_t*>(d3d::getPointer(b));
    return std::vector<uint8_t>(p, p + size);
}
template <class T> std::vector<T> read(d3d::Texture* t, uint32_t sub = 0, uint32_t aspect = 0) {
    const std::vector<uint8_t> bytes = read_bytes(t, sub, aspect);
    std::vector<T> out(bytes.size() / sizeof(T));
    std::memcpy(out.data(), bytes.data(), out.size() * sizeof(T));
    return out;
}
template <class T> std::vector<T> read(d3d::Buffer* t) {
    const uint32_t size = d3d::getSize(t);
    Buffer b(buffer(size, 0, nullptr, d3d::Memory::Readback));
    List l(d3d::createCommandList("read"));
    d3d::begin(l);
    d3d::copyBuffer(l, b, 0, t, 0, size);
    CHECK(run(l));
    std::vector<T> out(size / sizeof(T));
    std::memcpy(out.data(), d3d::getPointer(b), out.size() * sizeof(T));
    return out;
}

// The rectangle shader and the plain colour one, and a list with a colour target, for the cases that look at state.
inline const Vec4 kFull = {-1, -1, 1, 1};
struct Scene {
    Shader quad{SHADER(Vertex, quad_vert, {bind(BindingType::ConstantBuffer, 0, 7, 3)})};
    Shader color{SHADER(Pixel, color_frag, {bind(BindingType::ConstantBuffer, 0, 0)})};
    List list{d3d::createCommandList("scene")};

    void begin(std::initializer_list<d3d::View*> colors, d3d::View* depth, float w, float h) {
        d3d::begin(list);
        d3d::setTargets(list, uint32_t(colors.size()), colors.begin(), depth);
        const d3d::Viewport vp = {0, 0, w, h, 0, 1};
        d3d::setViewports(list, 1, &vp);
        d3d::setShader(list, Stage::Vertex, quad);
        d3d::setShader(list, Stage::Pixel, color);
    }
    void rect(const Vec4& r, float z = 0.5f, uint32_t instances = 1) {
        const Vec4 c[2] = {r, {z, z, 0, 0}};
        constants(list, Stage::Vertex, 0, c, sizeof(c));
        d3d::draw(list, 6, 0, instances);
    }
    void rect(const Vec4& r, const Vec4& rgba, float z = 0.5f) {
        constants(list, Stage::Pixel, 0, &rgba, sizeof(rgba));
        rect(r, z);
    }
};

}  // namespace d3d_test
using namespace d3d_test;

// Cases: a function that runs them. The setups after the first are smaller GPUs.
#define D3D_TEST_MAIN(cases) \
    TEST_MAIN_BEGIN \
    static const d3d_test::Setup setups[] = {{"as it is", 0, false, false}, {"robust buffers", 0, true, false}, {"no null descriptors, no divisors", Feature::NullDescriptors | Feature::InstanceStepRate, false, false}, \
        {"a small phone", 0xffffffffu, false, true}}; \
    for (const d3d_test::Setup& setup : setups) { \
        std::printf("== %s\n", setup.name); \
        if (!d3d_test::start(setup)) { std::printf("no Vulkan GPU for nue::d3d: skipped\n"); break; } \
        std::printf("validation layer: %s; features 0x%x; per stage: %u textures, %u samplers, %u constant buffers, %u storage buffers\n", d3d::validationActive() ? "on" : "not on this machine", \
            d3d::getCaps().features, d3d::getCaps().maxTexturesPerStage, d3d::getCaps().maxSamplersPerStage, d3d::getCaps().maxConstantBuffersPerStage, d3d::getCaps().maxStorageBuffersPerStage); \
        cases(); \
        d3d::waitIdle(); \
        d3d::Stats stats; d3d::getStats(&stats); \
        bgfx::shutdown(); \
        d3d::getStats(&stats); \
        CHECK_EQ(stats.validationErrors, 0u); \
    } \
    TEST_MAIN_END
