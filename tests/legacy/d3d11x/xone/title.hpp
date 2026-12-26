// A title that calls the console's Direct3D the way compiled titles do: imports by name, methods of the device through its table, methods of a context through the
// table inside the object. Everything goes through the bridge of legacy_xone.
#pragma once
#include "common.hpp"
#include "nue_legacy/d3d11x/placed_gpu.hpp"
#include "nue_legacy/d3d11x/xone.hpp"
#include "nue_legacy/xone/library.hpp"
#include "xone/abi.hpp"
#include <stdexcept>

namespace d3d11x_test {
namespace abi = nue::legacy::xone;
namespace xo = nue::d3d11x::xone;
using xo::HResult;

inline constexpr abi::Guid kDevice{0xdb6f6ddb, 0xac77, 0x4e88, {0x82, 0x53, 0x81, 0x9d, 0xf9, 0xbb, 0xf1, 0x40}}, kDeviceX{0x88671610, 0x712e, 0x4f1e, {0x84, 0xab, 0x01, 0xb5, 0x94, 0x8b, 0xd3, 0x73}},
    kDxgiDevice{0x77db970f, 0x6276, 0x48ba, {0xba, 0x28, 0x07, 0x01, 0x43, 0xb4, 0x39, 0x2c}}, kFactory{0x50c83a1c, 0xe072, 0x4c48, {0x87, 0xb0, 0x36, 0x30, 0xfa, 0x36, 0xa6, 0xd0}},
    kTexture2D{0x6f15aaf2, 0xd208, 0x4e89, {0x9a, 0xb4, 0x48, 0x95, 0x35, 0xd3, 0x4f, 0x9c}}, kContextX{0x9458fe06, 0xc78d, 0x47f7, {0x96, 0xa0, 0xec, 0x7b, 0x72, 0x7b, 0xe1, 0xe9}};

struct Title {
    NullGpu gpu;
    std::vector<std::string> log;
    void *device = nullptr, *context = nullptr;

    explicit Title(bool probe = false, GpuCaps caps = {}) : gpu(caps) {
        abi::set_fatal_handler([](const char* text) { throw std::runtime_error(text); });
        xo::HostDesc h;
        h.gpu = &gpu; h.probe = probe; h.log = [this](const std::string& s) { log.push_back(s); };
        CHECK(xo::install(h));
        const uint32_t parameters[14] = {0x1000b, 0x4000000};
        CHECK_EQ(import<HResult>("d3d11_x.dll", "D3D11XCreateDeviceX", parameters, &device, &context), abi::S_Ok);
    }
    ~Title() { xo::uninstall(); abi::set_fatal_handler(nullptr); }

    template <class R = void, class... A> static R import(const char* library, const char* name, A... a) { return abi::call_guest<R>(abi::current(), abi::resolve_import(library, name, 0), a...); }
    template <class R = void, class... A> static R method(void* object, unsigned slot, A... a) { return abi::call_method<R>(abi::current(), object, slot, a...); }
    template <class R = void, class... A> static R on(void* context, unsigned slot, A... a) {
        uint64_t target;
        std::memcpy(&target, static_cast<const char*>(context) + 0x3d0 + 8 * slot, 8);
        return abi::call_guest<R>(abi::current(), target, context, a...);
    }
    template <class... A> void* create(unsigned slot, A... a) {
        void* out = nullptr;
        CHECK_EQ(method<HResult>(device, slot, a..., &out), abi::S_Ok);
        CHECK(out != nullptr);
        return out;
    }
    static uint32_t release(void* o) { return method<uint32_t>(o, 2); }
    static void topology(void* context, uint32_t primitive) { const uint64_t word = uint64_t(primitive << 9) << 32; std::memcpy(static_cast<char*>(context) + 0x170, &word, 8); }      // as the headers do

    void* buffer(uint32_t bytes, uint32_t bind, uint32_t usage = 0) {
        const xo::BufferDescAbi d{bytes, usage, bind, 0, 0, 0, 0, 0};
        return create(3, &d, static_cast<void*>(nullptr));
    }
    void* texture(uint32_t w, uint32_t h, Format f, uint32_t bind, uint32_t mips = 1) {
        const xo::Texture2DDescAbi d{w, h, mips, 1, uint32_t(f), 1, 0, 0, bind, 0, 0x60000, 0, 0};      // misc: "in ESRAM"
        return create(5, &d, static_cast<void*>(nullptr));
    }

    // d3d11x_test::Scene again, object by object in the same order.
    void *vs, *ps, *layout, *frame, *palette, *vertices, *indices, *image, *target_image, *depth_image, *image_view, *target, *depth;
    void scene() {
        void* const none = nullptr;
        vs = create(12, k_textured_vs, uint64_t(sizeof k_textured_vs), none); ps = create(15, k_textured_ps, uint64_t(sizeof k_textured_ps), none);
        const xo::InputElementAbi e[] = {{"position", 0, 6, 0, kAll, 0, 0}, {"TEXCOORD", 0, 34, 0, kAll, 0, 0}, {"BLENDINDICES", 0, 30, 1, 0, 1, 1}};
        layout = create(11, e, 3u, k_textured_vs, uint64_t(sizeof k_textured_vs));
        frame = buffer(256, BindConstantBuffer, 2); palette = buffer(256, BindConstantBuffer);
        vertices = buffer(1024, BindVertexBuffer); indices = buffer(512, BindIndexBuffer);
        image = texture(64, 64, Format::BC1_UNORM, BindShaderResource, 0);
        target_image = texture(128, 72, Format::R8G8B8A8_UNORM, BindRenderTarget | BindShaderResource);
        depth_image = texture(128, 72, Format::R32_TYPELESS, BindDepthStencil | BindShaderResource);
        image_view = create(7, image, none);
        target = create(9, target_image, none);
        const xo::DepthViewDescAbi d{40, 3, 0, {0}};
        depth = create(10, depth_image, &d);
        bind(context);
    }
    void bind(void* c) {
        void* const none = nullptr;
        on(c, 12, vs, none, 0u); on(c, 10, ps, none, 0u);
        on(c, 18, layout); topology(c, 4);
        on(c, 8, 0u, 1u, &frame); on(c, 8, 3u, 1u, &palette);
        void* const v[2] = {vertices, vertices};
        const uint32_t strides[2] = {16, 4}, offsets[2] = {0, 512};
        on(c, 19, 0u, 2u, v, strides, offsets); on(c, 20, 0u, indices, 0u);
        on(c, 9, 0u, 1u, &image_view); on(c, 9, 116u, 1u, &image_view);
        on(c, 33, 1u, &target, depth);
        const Viewport port{0, 0, 128, 72, 0, 1};
        on(c, 44, 1u, &port);
    }
};

struct Direct {                                     // the same through Level A
    NullGpu gpu;
    PlacedGpu placed{gpu};
    Device device{placed};
    Scene scene{device};
};

}  // namespace d3d11x_test
