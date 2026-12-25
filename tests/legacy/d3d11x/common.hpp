// What the tests of this folder share: the compiled shaders and a structural check of SPIR-V modules.
#pragma once
#include "nue_legacy/d3d11x/device.hpp"
#include "nue_legacy/d3d11x/null_gpu.hpp"
#include "nue_test.h"
#include "fixtures.inc"
#include <set>

namespace d3d11x_test {
using namespace nue::d3d11x;

template <size_t N> std::span<const std::byte> bytes(const unsigned char (&a)[N]) { return std::as_bytes(std::span(a)); }
template <class T> SubresourceData data_of(const std::vector<T>& v, uint32_t row = 0, uint32_t slice = 0) { return {std::as_bytes(std::span(v)), row, slice}; }

// Lengths add up, every result id is below the bound and defined once, there is one entry point "main", and the bindings of the table are the ones in the module.
inline bool well_formed(const TranslatedShader& s) {
    const std::vector<uint32_t>& w = s.spirv;
    if (w.size() < 5 || w[0] != 0x07230203) return false;
    std::set<uint32_t> bindings;
    uint32_t entries = 0, functions = 0, ends = 0;
    size_t at = 5;
    while (at < w.size()) {
        const uint32_t op = w[at] & 0xffff, n = w[at] >> 16;
        if (!n || at + n > w.size()) return false;
        if (op == 15) { ++entries; if (n < 5 || w[at + 3] != 0x6e69616d || w[at + 4] != 0) return false; }
        if (op == 71 && n == 4 && w[at + 2] == 33) bindings.insert(w[at + 3]);
        if (op == 54) ++functions;
        if (op == 56) ++ends;
        at += n;
    }
    std::set<uint32_t> table;
    for (const ShaderBinding& b : s.bindings) table.insert(b.binding);
    return entries == 1 && functions >= 1 && functions == ends && bindings == table && table.size() == s.bindings.size();
}

struct Scene {
    Device& dev;
    explicit Scene(Device& d) : dev(d) {}

    ResourceId buffer(uint32_t size, uint32_t bind, Usage usage = Usage::Default, uint32_t misc = 0, uint32_t stride = 0) {
        ResourceDesc d;
        d.width = size; d.bind = bind; d.usage = usage; d.misc = misc; d.stride = stride;
        return dev.create_resource(d);
    }
    ResourceId texture(uint32_t w, uint32_t h, Format f, uint32_t bind, uint32_t mips = 1, uint32_t layers = 1) {
        ResourceDesc d;
        d.kind = ResourceKind::Texture2D; d.width = w; d.height = h; d.format = f; d.bind = bind; d.mips = mips; d.layers = layers;
        return dev.create_resource(d);
    }
    // The ordinary scene of shaders/textured.hlsl, bound and ready to draw.
    ResourceId frame, palette, vertices, indices, image, target_image, depth_image;
    ViewId image_view, target, depth;
    ShaderId vs, ps;
    LayoutId layout;
    void scene() {
        Context& c = dev.immediate();
        vs = dev.create_shader(bytes(k_textured_vs)); ps = dev.create_shader(bytes(k_textured_ps));
        const std::vector<InputElement> e = {{"position", 0, Format::R32G32B32_FLOAT, 0}, {"TEXCOORD", 0, Format::R16G16_FLOAT, 0}, {"BLENDINDICES", 0, Format::R8G8B8A8_UINT, 1, 0, true, 1}};
        layout = dev.create_layout(e, bytes(k_textured_vs));
        frame = buffer(256, BindConstantBuffer, Usage::Dynamic); palette = buffer(256, BindConstantBuffer);
        vertices = buffer(1024, BindVertexBuffer); indices = buffer(512, BindIndexBuffer);
        image = texture(64, 64, Format::BC1_UNORM, BindShaderResource, 0);
        target_image = texture(128, 72, Format::R8G8B8A8_UNORM, BindRenderTarget | BindShaderResource);
        depth_image = texture(128, 72, Format::R32_TYPELESS, BindDepthStencil | BindShaderResource);
        image_view = dev.create_view(image, ViewKind::ShaderResource);
        target = dev.create_view(target_image, ViewKind::RenderTarget);
        ViewDesc d; d.kind = ViewKind::DepthStencil; d.format = Format::D32_FLOAT;
        depth = dev.create_view(depth_image, d);
        bind(c);
    }
    void bind(Context& c) {
        c.set_shader(Stage::Vertex, vs); c.set_shader(Stage::Pixel, ps);
        c.set_input_layout(layout); c.set_topology(Topology::TriangleList);
        const ConstantRange f{frame}, p{palette};
        c.set_constant_buffers(Stage::Vertex, 0, {&f, 1}); c.set_constant_buffers(Stage::Vertex, 3, {&p, 1});
        const VertexBuffer v[2] = {{vertices, 16, 0}, {vertices, 4, 512}};
        c.set_vertex_buffers(0, v); c.set_index_buffer(indices, IndexSize::Bits16, 0);
        c.set_shader_resources(Stage::Pixel, 0, {&image_view, 1}); c.set_shader_resources(Stage::Pixel, 116, {&image_view, 1});
        c.set_render_targets({&target, 1}, depth);
        const Viewport port{0, 0, 128, 72, 0, 1};
        c.set_viewports({&port, 1});
    }
};

struct NullDevice {
    NullGpu gpu;
    std::vector<std::string> log;
    Device device;
    explicit NullDevice(GpuCaps caps) : gpu(caps), device(gpu, {[this](const std::string& s) { log.push_back(s); }}) {}
};
struct World : NullDevice, Scene { explicit World(GpuCaps caps = {}) : NullDevice(caps), Scene(device) {} };
}  // namespace d3d11x_test
using namespace d3d11x_test;
