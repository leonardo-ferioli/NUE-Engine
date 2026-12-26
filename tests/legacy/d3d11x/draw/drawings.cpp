// What is drawn. Every function starts from an empty device and gives back the images to compare.
#include "draw/harness.hpp"
#include "nue_legacy/d3d11x/tiling.hpp"
#include <atomic>
#include <chrono>
#include <thread>

namespace d3d11x_test {
namespace {

std::vector<uint32_t> noise(size_t n, uint32_t seed) { std::vector<uint32_t> v(n); for (uint32_t& x : v) x = seed = seed * 1664525u + 1013904223u; return v; }
std::vector<float> smooth(size_t n, uint32_t seed) { std::vector<float> v(n); for (float& x : v) { seed = seed * 1664525u + 1013904223u; x = float(seed >> 16) / 65536.0f; } return v; }

struct Tool : Scene {
    ShaderId vs, ps;
    ResourceId constants;
    using Scene::Scene;
    explicit Tool(Device& d) : Scene(d) {
        vs = d.create_shader(bytes(k_quad_vs)); ps = d.create_shader(bytes(k_quad_ps));
        constants = buffer(256, BindConstantBuffer, Usage::Dynamic);
        CHECK(vs && ps && constants);
    }
    struct Quad { std::array<float, 4> rect{-1, 1, 1, -1}, colour{1, 1, 1, 1}; float depth = 0.5f, textured = 0, level = 0, spin = 0; };
    ViewId target(ResourceId r) { return dev.create_view(r, ViewKind::RenderTarget); }
    void use(uint32_t w, uint32_t h, std::span<const ViewId> targets, ViewId depth = {}) {
        Context& c = dev.immediate();
        c.set_shader(Stage::Vertex, vs); c.set_shader(Stage::Pixel, ps); c.set_topology(Topology::TriangleStrip);
        c.set_render_targets(targets, depth);
        const Viewport v{0, 0, float(w), float(h), 0, 1};
        c.set_viewports({&v, 1});
        const ConstantRange r{constants};
        c.set_constant_buffers(Stage::Vertex, 1, {&r, 1}); c.set_constant_buffers(Stage::Pixel, 1, {&r, 1});
    }
    void quad(const Quad& q, uint32_t instances = 1) {
        Context& c = dev.immediate();
        const Mapped m = c.map(constants, 0, MapType::WriteDiscard);
        if (!m.bytes.empty()) std::memcpy(m.bytes.data(), &q, sizeof q);
        c.unmap(constants, 0);
        c.draw({4, instances});
    }
};

Images textured(Device& d) {
    Scene s(d);
    s.scene();
    Context& c = d.immediate();
    struct Vertex { float x, y, z; uint16_t u, v; };
    const std::vector<Vertex> v = {{-0.9f, -0.8f, 0.1f, 0, 0x4000}, {0.9f, -0.7f, 0.9f, 0x4000, 0x4000}, {-0.8f, 0.8f, 0.1f, 0, 0}, {0.7f, 0.9f, 0.6f, 0x4000, 0}};   // half floats: 0 and 2
    const std::vector<uint8_t> palette_index = {3, 0, 0, 0, 7, 0, 0, 0};
    const std::vector<uint16_t> index = {9, 9, 0, 1, 2, 2, 1, 3};
    const Box first{0, 0, 0, uint32_t(v.size() * sizeof(Vertex)), 1, 1}, second{512, 0, 0, 520, 1, 1}, third{0, 0, 0, 16, 1, 1};
    c.update(s.vertices, 0, &first, data_of(v)); c.update(s.vertices, 0, &second, data_of(palette_index)); c.update(s.indices, 0, &third, data_of(index));
    c.update(s.palette, 0, nullptr, data_of(smooth(64, 5)));
    const std::vector<float> frame = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0.05f, 0, 0, 1, 1.5f, 1.2f, 1, 1};   // stored by columns, as HLSL packs it: the position is a row vector
    const Mapped m = c.map(s.frame, 0, MapType::WriteDiscard);
    if (!m.bytes.empty()) std::memcpy(m.bytes.data(), frame.data(), frame.size() * 4);
    c.unmap(s.frame, 0);
    for (uint32_t i = 0; i < 7; ++i) {   // BC1 blocks
        const SubresourceLayout l = subresource_layout(*d.describe(s.image), i);
        c.update(s.image, i, nullptr, data_of(noise(l.size / 4, 77 + i), l.row_pitch, l.slice_pitch));
    }
    SamplerDesc wrap;
    wrap.address_u = wrap.address_v = 1;
    const SamplerId sampler = d.create_sampler(wrap);
    c.set_samplers(Stage::Pixel, 2, {&sampler, 1});
    c.clear_color(s.target, {0.1f, 0.2f, 0.3f, 1}); c.clear_depth(s.depth, ClearDepth, 1, 0);
    c.draw({6, 2, 2, 0, 0, true});
    return {read_texture(d, s.target_image, "colour"), read_texture(d, s.depth_image, "depth")};
}

Images blending(Device& d) {
    Tool t(d);
    Context& c = d.immediate();
    const ResourceId a = t.texture(64, 64, Format::R8G8B8A8_UNORM, BindRenderTarget), b = t.texture(64, 64, Format::R16G16B16A16_FLOAT, BindRenderTarget);
    const ViewId v[2] = {t.target(a), t.target(b)};
    t.use(64, 64, v);
    c.clear_color(v[0], {0.2f, 0.4f, 0.6f, 0.8f}); c.clear_color(v[1], {0, 0, 0, 0});
    for (uint32_t i = 0; i < 16; ++i) {
        BlendDesc bd;
        bd.independent = i & 1;
        static constexpr uint32_t factors[] = {2, 5, 6, 3, 9, 14, 15, 7};
        bd.targets[0] = {true, factors[i % 8], factors[(i / 2 + 3) % 8], 1 + i % 5, i % 2 ? 2u : 5u, 6, 1, i == 7 ? 5u : 15u};
        bd.targets[1] = {i % 3 == 0, 2, 2, 1, 2, 2, 1, 15};
        c.set_blend(d.create_blend(bd), {0.3f, 0.5f, 0.7f, 0.9f}, 0xffffffff);
        const float x = -1 + 0.5f * float(i % 4), y = -1 + 0.5f * float(i / 4);
        t.quad({{x, y + 0.4f, x + 0.45f, y}, {0.9f, 0.5f, 0.25f, 0.6f}}, 2);
    }
    return {read_texture(d, a, "blended"), read_texture(d, b, "second target")};
}

Images depth_and_stencil(Device& d) {
    Tool t(d);
    Context& c = d.immediate();
    const ResourceId colour = t.texture(96, 64, Format::R8G8B8A8_UNORM, BindRenderTarget), depth = t.texture(96, 64, Format::R24G8_TYPELESS, BindDepthStencil | BindShaderResource);
    const ViewId v = t.target(colour);
    ViewDesc dd;
    dd.kind = ViewKind::DepthStencil; dd.format = Format::D24_UNORM_S8_UINT;
    const ViewId dv = d.create_view(depth, dd);
    t.use(96, 64, {&v, 1}, dv);
    c.clear_color(v, {}); c.clear_depth(dv, ClearDepth | ClearStencil, 0.75f, 3);
    RasterDesc r;
    r.scissor = true; r.cull = 1;
    c.set_raster(d.create_raster(r));
    const Rect cut{10, 5, 80, 60};
    c.set_scissors({&cut, 1});
    DepthDesc mark;
    mark.stencil = true; mark.front = mark.back = {1, 4, 3, Comparison::Always};                    // passes: replace; behind: one more
    c.set_depth(d.create_depth(mark), 9);
    t.quad({{-0.8f, 0.8f, 0.2f, -0.5f}, {1, 0, 0, 1}, 0.5f}); t.quad({{-0.2f, 0.4f, 0.9f, -0.9f}, {0, 1, 0, 1}, 0.8f});
    DepthDesc only;
    only.comparison = Comparison::Always; only.depth_write = false; only.stencil = true; only.write_mask = 0; only.front = only.back = {1, 1, 1, Comparison::Equal};
    const DepthId equal = d.create_depth(only);
    c.set_depth(equal, 9); t.quad({{-1, 1, 1, 0}, {0, 0, 1, 1}, 0.9f});
    c.set_depth(equal, 4); t.quad({{-1, 0, 1, -1}, {1, 1, 0, 1}, 0.9f});
    // The depth as a texture.
    const ResourceId shown = t.texture(96, 64, Format::R32G32B32A32_FLOAT, BindRenderTarget);
    const ViewId sv = t.target(shown);
    ViewDesc sd;
    sd.format = Format(46);   // R24_UNORM_X8_TYPELESS
    const ViewId image = d.create_view(depth, sd);
    c.set_raster({}); c.set_depth({}, 0);
    t.use(96, 64, {&sv, 1});
    c.set_shader_resources(Stage::Pixel, 0, {&image, 1});
    SamplerDesc point;
    point.filter = 0;
    const SamplerId s = d.create_sampler(point);
    c.set_samplers(Stage::Pixel, 0, {&s, 1});
    t.quad({{-1, 1, 1, -1}, {1, 1, 1, 1}, 0.5f, 1});
    return {read_texture(d, colour, "colour"), read_texture(d, shown, "depth as a texture")};
}

Images copies_and_mips(Device& d) {
    Tool t(d);
    Context& c = d.immediate();
    ResourceDesc rd;
    rd.kind = ResourceKind::Texture2D; rd.width = rd.height = 64; rd.mips = 0; rd.format = Format::R8G8B8A8_UNORM; rd.bind = BindRenderTarget | BindShaderResource; rd.misc = MiscGenerateMips;
    const ResourceId a = d.create_resource(rd), from = d.create_resource(rd);
    std::vector<uint32_t> steps(64 * 64);
    for (uint32_t i = 0; i < steps.size(); ++i) steps[i] = 0xff000000 | (i % 64 * 4) | (i / 64 * 4) << 8 | ((i % 64 / 16 + i / 64 / 16) % 2 ? 0xff0000u : 0u);
    c.update(from, 0, nullptr, data_of(steps, 256));
    c.copy_resource(a, from);
    const Box part{4, 4, 0, 28, 20, 1};
    c.copy_region(a, 0, 32, 40, 0, from, 0, &part);
    const ViewId whole = d.create_view(a, ViewKind::ShaderResource);
    c.generate_mips(whole);
    // Several samples, resolved.
    rd.mips = 1; rd.samples = 4; rd.bind = BindRenderTarget; rd.misc = 0;
    const ResourceId ms = d.create_resource(rd), one = t.texture(64, 64, Format::R8G8B8A8_UNORM, BindRenderTarget);
    const ViewId mv = t.target(ms);
    c.clear_color(mv, {0, 0, 0, 1});
    t.use(64, 64, {&mv, 1});
    c.set_shader_resources(Stage::Pixel, 0, {&whole, 1});
    const SamplerId s = d.create_sampler({});
    c.set_samplers(Stage::Pixel, 0, {&s, 1});
    t.quad({{-0.77f, 0.83f, 0.61f, -0.59f}, {1, 1, 1, 1}, 0.5f, 1, 2.5f});
    c.resolve(one, 0, ms, 0, Format::R8G8B8A8_UNORM);
    return {read_texture(d, a, "copied"), read_texture(d, a, "mip 1", 1), read_texture(d, a, "mip 3", 3), read_texture(d, one, "resolved")};
}

Images constants_with_offsets(Device& d) {
    Tool t(d);
    Context& c = d.immediate();
    const ResourceId a = t.texture(64, 64, Format::R8G8B8A8_UNORM, BindRenderTarget), big = t.buffer(65536, BindConstantBuffer, Usage::Dynamic);
    const ViewId v = t.target(a);
    t.use(64, 64, {&v, 1});
    c.clear_color(v, {});
    for (int frame = 0; frame < 3; ++frame) {   // discard once, then no overwrite: the way a game fills one large buffer
        for (uint32_t i = 0; i < 16; ++i) {
            const Mapped m = c.map(big, 0, i ? MapType::WriteNoOverwrite : MapType::WriteDiscard);
            const float x = -1 + 0.5f * float(i % 4), y = -1 + 0.5f * float(i / 4);
            const Tool::Quad q{{x, y + 0.4f, x + 0.4f, y}, {float(i) / 16, float(frame) / 2, 1 - float(i) / 16, 1}};
            if (!m.bytes.empty()) std::memcpy(m.bytes.data() + i * 256, &q, sizeof q);
            c.unmap(big, 0);
            const ConstantRange r{big, i * 16, 16};
            c.set_constant_buffers(Stage::Vertex, 1, {&r, 1}); c.set_constant_buffers(Stage::Pixel, 1, {&r, 1});
            c.draw({4});
        }
        c.flush();
    }
    return {read_texture(d, a, "grid")};
}

Images recorded_lists(Device& d) {
    Tool t(d);
    const ResourceId a = t.texture(64, 64, Format::R8G8B8A8_UNORM, BindRenderTarget);
    const ViewId v = t.target(a);
    d.immediate().clear_color(v, {0, 0, 0, 1});
    t.use(64, 64, {&v, 1});
    for (int k = 0; k < 4; ++k) {
        auto r = d.create_deferred();
        r->set_shader(Stage::Vertex, t.vs); r->set_shader(Stage::Pixel, t.ps); r->set_topology(Topology::TriangleStrip); r->set_render_targets({&v, 1}, {});
        const Viewport port{float(k * 16), 0, 16, 64, 0, 1};
        r->set_viewports({&port, 1});
        r->inherit(BindingClass::ConstantBuffer, Stage::Vertex, 1, Stage::Vertex, 1); r->inherit(BindingClass::ConstantBuffer, Stage::Pixel, 1, Stage::Vertex, 1);
        for (int i = 0; i < 3; ++i) {
            const Mapped m = r->map(t.constants, 0, MapType::WriteDiscard, false);
            const Tool::Quad q{{-1, 1 - 0.6f * float(i), 1, 0.5f - 0.6f * float(i)}, {float(k) / 3, float(i) / 2, 0.5f, 1}};
            std::memcpy(m.bytes.data(), &q, sizeof q);
            r->unmap(t.constants, 0);
            r->draw({4});
        }
        const ListId l = d.finish(*r);
        d.immediate().execute(l, true);
        d.destroy(l);
    }
    return {read_texture(d, a, "lists")};
}

Images points_to_layers(Device& d) {
    const ShaderId gs = d.create_shader(bytes(k_points_gs));
    if (!gs) return {};   // no geometry shaders here (phones)
    Tool t(d);
    Context& c = d.immediate();
    const ResourceId a = t.texture(32, 32, Format::R8G8B8A8_UNORM, BindRenderTarget, 1, 3), size = t.buffer(16, BindConstantBuffer);
    const ViewId v = t.target(a);
    c.clear_color(v, {0, 0, 0.2f, 1});
    c.update(size, 0, nullptr, data_of(std::vector<float>{0.3f, 0.4f, 0, 0}));
    t.use(32, 32, {&v, 1});
    c.set_shader(Stage::Geometry, gs); c.set_topology(Topology::PointList);
    const ConstantRange r{size};
    c.set_constant_buffers(Stage::Geometry, 0, {&r, 1});
    RasterDesc rd;
    rd.cull = 1;
    c.set_raster(d.create_raster(rd));
    const Mapped m = c.map(t.constants, 0, MapType::WriteDiscard);
    const Tool::Quad q{{-0.5f, 0.4f, 0.5f, -0.4f}, {0.9f, 0.6f, 0.3f, 1}};
    if (!m.bytes.empty()) std::memcpy(m.bytes.data(), &q, sizeof q);
    c.unmap(t.constants, 0);
    c.draw({3});
    return {read_texture(d, a, "layer 0", 0), read_texture(d, a, "layer 1", 1), read_texture(d, a, "layer 2", 2)};
}

Images plain_points(Device& d) {
    Tool t(d);
    Context& c = d.immediate();
    const ResourceId a = t.texture(32, 32, Format::R8G8B8A8_UNORM, BindRenderTarget);
    const ViewId v = t.target(a);
    c.clear_color(v, {});
    t.use(32, 32, {&v, 1});
    c.set_topology(Topology::PointList);
    t.quad({{-0.7f, 0.6f, 0.5f, -0.4f}, {0.9f, 0.6f, 0.3f, 1}}, 3);
    return {read_texture(d, a, "points")};
}

// Arguments in a buffer, and everything that comes back from the GPU: queries, fences, a value written at the end of the work.
Images indirect_and_answers(Device& d) {
    Tool t(d);
    Context& c = d.immediate();
    const ResourceId a = t.texture(64, 64, Format::R8G8B8A8_UNORM, BindRenderTarget), z = t.texture(64, 64, Format::R32_TYPELESS, BindDepthStencil);
    const ViewId v = t.target(a);
    ViewDesc dd;
    dd.kind = ViewKind::DepthStencil; dd.format = Format::D32_FLOAT;
    const ViewId zv = d.create_view(z, dd);
    const ResourceId args = t.buffer(64, BindVertexBuffer, Usage::Default, MiscDrawIndirect), index = t.buffer(16, BindIndexBuffer);
    c.update(args, 0, nullptr, data_of(std::vector<uint32_t>{4, 2, 0, 0, /* indexed */ 4, 3, 2, 0, 0, 0, 0, 0, 0, 0, 0, 0}));
    c.update(index, 0, nullptr, data_of(std::vector<uint16_t>{9, 9, 0, 1, 2, 3, 0, 0}));
    c.clear_color(v, {}); c.clear_depth(zv, ClearDepth, 1, 0);
    t.use(64, 64, {&v, 1}, zv);
    RasterDesc biased;
    biased.cull = 1; biased.depth_bias = 1000000; biased.slope_bias = 1;
    c.set_raster(d.create_raster(biased));
    const QueryId count = d.create_query(QueryType::Occlusion), any = d.create_query(QueryType::OcclusionPredicate), end = d.create_query(QueryType::Event), time = d.create_query(QueryType::Timestamp);
    const Tool::Quad q{{-0.8f, 0.6f, 0.3f, -0.5f}, {0.8f, 0.7f, 0.2f, 1}, 0.4f};
    const Mapped m = c.map(t.constants, 0, MapType::WriteDiscard);
    if (!m.bytes.empty()) std::memcpy(m.bytes.data(), &q, sizeof q);
    c.unmap(t.constants, 0);
    c.begin_query(count); c.draw_indirect(args, 0, false); c.end_query(count);
    c.set_index_buffer(index, IndexSize::Bits16, 0);
    c.begin_query(any); c.draw_indirect(args, 16, true); c.end_query(any);
    c.end_query(time); c.end_query(end);
    static uint64_t mark;   // outlives the test when the GPU is late
    mark = 0;
    c.write_when_done(&mark, 77);
    const uint64_t fence = d.insert_fence();
    d.wait_fence(fence);
    CHECK(!d.fence_pending(fence));
    CHECK(d.insert_fence() > fence);
    Image answers{"answers", Format::R32_UINT, 4, 1, std::vector<std::byte>(16)};
    const auto ask = [&](QueryId q, uint32_t size, size_t at) {
        uint64_t value = 0;
        int tries = 0;
        while (!d.query_result(q, std::as_writable_bytes(std::span(&value, 1)).first(size)) && ++tries < 2000) std::this_thread::sleep_for(std::chrono::milliseconds(1));
        CHECK(tries < 2000);
        const uint32_t low = at == 3 ? value != 0 : uint32_t(value);
        std::memcpy(&answers.bytes[at * 4], &low, 4);
    };
    ask(count, 8, 0); ask(any, 4, 1); ask(end, 4, 2); ask(time, 8, 3);
    for (int i = 0; i < 2000 && std::atomic_ref(mark).load() != 77; ++i) std::this_thread::sleep_for(std::chrono::milliseconds(1));
    CHECK_EQ(std::atomic_ref(mark).load(), uint64_t(77));
    return {read_texture(d, a, "colour"), read_texture(d, z, "biased depth"), answers};
}

Images every_instruction(Device& d) {
    Scene s(d);
    Context& c = d.immediate();
    const ShaderId vs = d.create_shader(bytes(k_stress_vs)), ps = d.create_shader(bytes(k_stress_ps));
    CHECK(vs && ps);
    c.set_shader(Stage::Vertex, vs); c.set_shader(Stage::Pixel, ps); c.set_topology(Topology::TriangleList);
    const auto shown = [&](ResourceId r, uint32_t slot, Format f = Format::Unknown) {
        ViewDesc whole;
        ViewId v = d.create_view(r, ViewKind::ShaderResource);
        if (f != Format::Unknown) { whole = *d.describe(v); whole.format = f; v = d.create_view(r, whole); }
        CHECK(bool(v));
        c.set_shader_resources(Stage::Pixel, slot, {&v, 1});
    };
    const auto filled = [&](ResourceDesc rd, uint32_t seed) {
        rd.bind = BindShaderResource;
        const ResourceId r = d.create_resource(rd);
        for (uint32_t i = 0; i < subresource_count(*d.describe(r)); ++i) {
            const SubresourceLayout l = subresource_layout(*d.describe(r), i);
            if (rd.format == Format::R32_FLOAT) c.update(r, i, nullptr, data_of(smooth(l.size / 4, seed + i), l.row_pitch, l.slice_pitch));
            else c.update(r, i, nullptr, data_of(noise(l.size / 4, seed + i), l.row_pitch, l.slice_pitch));
        }
        return r;
    };
    ResourceDesc t2;
    t2.kind = ResourceKind::Texture2D; t2.format = Format::R8G8B8A8_UNORM; t2.width = 32; t2.height = 16; t2.layers = 4; t2.mips = 3;
    shown(filled(t2, 1), 1);
    ResourceDesc sh = t2; sh.format = Format::R32_FLOAT; sh.layers = 1; sh.width = sh.height = 32; sh.mips = 0;
    shown(filled(sh, 2), 2);
    ResourceDesc cube = t2; cube.width = cube.height = 16; cube.layers = 6; cube.misc = MiscTextureCube; cube.mips = 0;
    shown(filled(cube, 3), 3);
    ResourceDesc vol; vol.kind = ResourceKind::Texture3D; vol.format = Format::R8G8B8A8_UNORM; vol.width = vol.height = vol.depth = 8;
    shown(filled(vol, 4), 4);
    ResourceDesc ms = t2; ms.width = ms.height = 64; ms.layers = ms.mips = 1; ms.samples = 4; ms.bind = BindShaderResource | BindRenderTarget;
    const ResourceId samples = d.create_resource(ms);
    c.clear_color(d.create_view(samples, ViewKind::RenderTarget), {0.25f, 0.5f, 0.75f, 1});
    shown(samples, 5);
    const auto data = [&](uint32_t size, uint32_t misc, uint32_t stride, const auto& v) { const ResourceId r = s.buffer(size, BindShaderResource, Usage::Default, misc, stride); c.update(r, 0, nullptr, data_of(v)); return r; };
    const ResourceId typed = data(256, 0, 0, noise(64, 5));
    ViewDesc tv; tv.dim = ViewDim::Buffer; tv.format = Format::R8G8B8A8_UINT;
    const ViewId typed_view = d.create_view(typed, tv);
    c.set_shader_resources(Stage::Pixel, 6, {&typed_view, 1});
    std::vector<float> lights = smooth(8 * 8, 6);
    for (uint32_t i = 0; i < 8; ++i) { const uint32_t kind = i % 5; std::memcpy(&lights[i * 8 + 7], &kind, 4); }
    shown(data(256, MiscStructured, 32, lights), 7);
    ViewDesc rv; rv.dim = ViewDim::Buffer; rv.flags = ViewRaw;
    const ViewId raw_view = d.create_view(data(256, MiscRawViews, 0, noise(64, 7)), rv);
    c.set_shader_resources(Stage::Pixel, 8, {&raw_view, 1});
    SamplerDesc clamp; clamp.filter = 0x15;
    SamplerDesc cmp; cmp.filter = 0x95; cmp.comparison = Comparison::LessEqual;
    const SamplerId samplers[2] = {d.create_sampler(clamp), d.create_sampler(cmp)};
    c.set_samplers(Stage::Pixel, 0, samplers);
    struct { float a[4], b[4]; int32_t i[4]; uint32_t u[4]; } params = {{0.4f, 1.7f, 0.5f, 0.6f}, {0.5f, -0.7f, 1.1f, 2.3f}, {-3, 5, 2, 9}, {7, 0x00f0ff13, 3, 0x12345678}};
    const ResourceId cb = s.buffer(64, BindConstantBuffer);
    c.update(cb, 0, nullptr, {std::as_bytes(std::span(&params, 1)), 0, 0});
    const ConstantRange r{cb};
    c.set_constant_buffers(Stage::Pixel, 0, {&r, 1});
    const ResourceId colour = s.texture(64, 64, Format::R32G32B32A32_FLOAT, BindRenderTarget), id = s.texture(64, 64, Format(3), BindRenderTarget), depth = s.texture(64, 64, Format::R32_TYPELESS, BindDepthStencil);
    const ViewId targets[2] = {d.create_view(colour, ViewKind::RenderTarget), d.create_view(id, ViewKind::RenderTarget)};
    ViewDesc dd; dd.kind = ViewKind::DepthStencil; dd.format = Format::D32_FLOAT;
    const ViewId dv = d.create_view(depth, dd);
    c.set_render_targets(targets, dv);
    c.clear_color(targets[0], {}); c.clear_color(targets[1], {}); c.clear_depth(dv, ClearDepth, 1, 0);
    DepthDesc always; always.comparison = Comparison::Always;
    c.set_depth(d.create_depth(always), 0);
    RasterDesc both; both.cull = 1;
    c.set_raster(d.create_raster(both));
    const Viewport port{0, 0, 64, 64, 0, 1};
    c.set_viewports({&port, 1});
    c.draw({3});
    return {read_texture(d, colour, "colour"), read_texture(d, id, "integers"), read_texture(d, depth, "depth")};
}

Images compute(Device& d, bool indirect) {
    Scene s(d);
    Context& c = d.immediate();
    const ShaderId cs = d.create_shader(bytes(k_compute_cs));
    CHECK(bool(cs));
    const ResourceId source = s.buffer(8 * 16, BindShaderResource, Usage::Default, MiscStructured, 16), sorted = s.buffer(1100 * 16, BindUnorderedAccess, Usage::Default, MiscStructured, 16);
    const ResourceId counters = s.buffer(256, BindUnorderedAccess, Usage::Default, MiscRawViews), live = s.buffer(256, BindUnorderedAccess, Usage::Default, MiscStructured, 4), dead = s.buffer(256, BindUnorderedAccess, Usage::Default, MiscStructured, 4);
    std::vector<float> items = smooth(32, 8);
    for (uint32_t i = 0; i < 8; ++i) { const uint32_t key = i * 5; std::memcpy(&items[i * 4], &key, 4); }
    c.update(source, 0, nullptr, data_of(items));
    c.update(dead, 0, nullptr, data_of(std::vector<uint32_t>(64, 41)));
    const ResourceId picture = s.texture(8, 4, Format::R32G32B32A32_FLOAT, BindUnorderedAccess), heads = s.texture(8, 4, Format::R32_UINT, BindUnorderedAccess);
    const auto storage = [&](ResourceId r, ViewDim dim, uint32_t flags = 0, Format f = Format::Unknown) { ViewDesc v; v.kind = ViewKind::UnorderedAccess; v.dim = dim; v.flags = flags; v.format = f; return d.create_view(r, v); };
    const ViewId u[6] = {storage(sorted, ViewDim::Buffer), storage(counters, ViewDim::Buffer, ViewRaw), storage(picture, ViewDim::Texture2D), storage(heads, ViewDim::Texture2D), storage(live, ViewDim::Buffer, ViewAppend), storage(dead, ViewDim::Buffer, ViewAppend)};
    for (const ViewId v : u) CHECK(bool(v));
    for (const uint32_t i : {0u, 1u, 4u}) c.clear_storage(u[i], {0, 0, 0, 0}, false);
    c.clear_storage(u[2], {}, true); c.clear_storage(u[3], {0xffffffff, 0, 0, 0}, false);
    c.set_shader(Stage::Compute, cs);
    const ViewId in = d.create_view(source, ViewKind::ShaderResource);
    c.set_shader_resources(Stage::Compute, 0, {&in, 1});
    const uint32_t start[6] = {kAll, kAll, kAll, kAll, 2, 40};
    c.set_unordered_views(Stage::Compute, 0, u, start);
    if (indirect) {
        const ResourceId args = s.buffer(32, BindVertexBuffer, Usage::Default, MiscDrawIndirect);
        c.update(args, 0, nullptr, data_of(std::vector<uint32_t>{9, 9, 9, 1, 1, 1, 9, 9}));
        c.dispatch_indirect(args, 12);
    } else c.dispatch(1, 1, 1);
    const ResourceId count = s.buffer(16, BindVertexBuffer);
    c.update(count, 0, nullptr, data_of(std::vector<uint32_t>(4, 0)));
    c.copy_counter(count, 0, u[4]); c.copy_counter(count, 4, u[5]);
    return {read_buffer(d, counters, "histogram"), read_texture(d, heads, "heads"), read_buffer(d, count, "hidden counters")};   // the rest depends on the order of the threads
}

// Colours of several samples read through the fragment mask, and the positions of the samples.
Images fragments(Device& d, uint32_t samples) {
    Tool t(d);
    Context& c = d.immediate();
    ResourceDesc rd;
    rd.kind = ResourceKind::Texture2D; rd.width = rd.height = 64; rd.format = Format::R16G16B16A16_FLOAT; rd.samples = samples; rd.bind = BindRenderTarget | BindShaderResource;
    const ResourceId ms = d.create_resource(rd);
    if (!ms) return {};                             // a device need not have 8 samples
    const ViewId target = t.target(ms);
    c.clear_color(target, {0.1f, 0.2f, 0.3f, 1});
    t.use(64, 64, {&target, 1});
    t.quad({{-0.77f, 0.83f, 0.61f, -0.59f}, {1, 0.5f, 0.25f, 1}, 0.5f, 0, 0, 0.3f});
    c.set_render_targets({}, {});
    ViewDesc m;
    m.format = samples == 8 ? Format::R32_UINT : Format::R8_UINT;
    const ViewId colour = d.create_view(ms, ViewKind::ShaderResource), mask = d.create_view(ms, m);
    CHECK(colour && mask);
    const ResourceId resolved = t.texture(64, 64, Format::R32G32B32A32_FLOAT, BindUnorderedAccess), positions = t.texture(64, 64, Format::R32G32B32A32_FLOAT, BindUnorderedAccess);
    const ViewId u[2] = {d.create_view(resolved, ViewKind::UnorderedAccess), d.create_view(positions, ViewKind::UnorderedAccess)};
    const ShaderId cs = d.create_shader(bytes(k_multisampled_cs));
    CHECK(cs && u[0] && u[1]);
    c.set_shader(Stage::Compute, cs);
    c.set_shader_resources(Stage::Compute, 0, {&colour, 1}); c.set_shader_resources(Stage::Compute, 127, {&mask, 1});
    c.set_unordered_views(Stage::Compute, 0, u, {});
    c.dispatch(8, 8, 1);
    return {read_texture(d, resolved, "resolved"), read_texture(d, positions, "sample positions")};
}

// Levels of a texture that arrive while it stays bound, and depth that is drawn through one texture and read through another in the same memory.
Images memory_of_the_title(Device& d, PlacedGpu& placed) {
    Tool t(d);
    Context& c = d.immediate();
    ResourceDesc rd;
    rd.kind = ResourceKind::Texture2D; rd.width = rd.height = 64; rd.mips = 3; rd.format = Format::R8G8B8A8_UNORM; rd.bind = BindShaderResource;
    tiling::Layout l;
    CHECK(tiling::compute(rd, tiling::Thin2D, l));
    std::vector<std::byte> memory(l.size);
    const auto load = [&](uint32_t mip, uint32_t colour) {
        const tiling::Level& x = l.planes[0].levels[mip];
        for (uint64_t i = 0; i < x.slice_bytes; i += 4) std::memcpy(memory.data() + x.offset + i, &colour, 4);
        placed.memory_changed();
    };
    const ViewId image = d.create_view(d.create_placed(rd, {memory, tiling::Thin2D}), ViewKind::ShaderResource);
    const ResourceId colour = t.texture(64, 16, Format::R8G8B8A8_UNORM, BindRenderTarget);
    const ViewId v = t.target(colour);
    SamplerDesc point;
    point.filter = 0;
    const SamplerId s = d.create_sampler(point);
    c.clear_color(v, {});
    t.use(64, 16, {&v, 1});
    c.set_shader_resources(Stage::Pixel, 0, {&image, 1}); c.set_samplers(Stage::Pixel, 0, {&s, 1});
    // Nothing is bound again between these: only the memory changes.
    const uint32_t arrives[4][2] = {{2, 0xff0000ff}, {1, 0xff00ff00}, {0, 0xffff0000}, {0, 0}};
    for (uint32_t i = 0; i < 4; ++i) { load(arrives[i][0], arrives[i][1]); t.quad({{-1 + 0.5f * float(i), 1, -0.5f + 0.5f * float(i), -1}, {1, 1, 1, 1}, 0.5f, 1}); }
    Images out = {read_texture(d, colour, "levels that arrive")};
    for (uint32_t i = 0; i < 4 && out[0].bytes.size() >= 64 * 16 * 4; ++i) {
        uint32_t seen;
        std::memcpy(&seen, &out[0].bytes[(8 * 64 + 8 + 16 * i) * 4], 4);
        CHECK_EQ(seen, i < 3 ? arrives[i][1] : arrives[1][1]);          // the last one: the large level is empty again
    }

    rd.width = 96; rd.height = 64; rd.mips = 1; rd.format = Format::D32_FLOAT; rd.bind = BindDepthStencil;
    CHECK(tiling::compute(rd, tiling::Depth2D0, l));
    std::vector<std::byte> fast(l.size);
    const ResourceId drawn = d.create_placed(rd, {fast, tiling::Depth2D0});
    rd.format = Format::R32_TYPELESS; rd.bind |= BindShaderResource;
    const ResourceId read = d.create_placed(rd, {fast, tiling::Depth2D0});
    ViewDesc dd, sd;
    dd.kind = ViewKind::DepthStencil; dd.format = Format::D32_FLOAT; sd.format = Format::R32_FLOAT;
    const ViewId dv = d.create_view(drawn, dd), depth = d.create_view(read, sd);
    const ResourceId shown = t.texture(96, 64, Format::R32G32B32A32_FLOAT, BindRenderTarget), other = t.texture(96, 64, Format::R8G8B8A8_UNORM, BindRenderTarget);
    const ViewId sv = t.target(shown), ov = t.target(other);
    c.set_shader_resources(Stage::Pixel, 0, {&image, 1});
    c.clear_depth(dv, ClearDepth, 1, 0);
    t.use(96, 64, {&ov, 1}, dv);
    t.quad({{-0.5f, 0.5f, 0.5f, -0.5f}, {1, 1, 1, 1}, 0.25f});
    t.use(96, 64, {&sv, 1});
    c.set_shader_resources(Stage::Pixel, 0, {&depth, 1});
    t.quad({{-1, 1, 1, -1}, {1, 1, 1, 1}, 0.5f, 1});
    out.push_back(read_texture(d, shown, "depth through another"));
    float centre = 0;
    if (out[1].bytes.size() >= 96 * 64 * 16) std::memcpy(&centre, &out[1].bytes[(32 * 96 + 48) * 16], 4);
    CHECK_EQ(centre, 0.25f);
    return out;
}

}  // namespace

std::vector<Drawing> drawings() {
    return {{"textured", textured, 6, 0.01}, {"blending", blending}, {"depth and stencil", depth_and_stencil}, {"copies and mips", copies_and_mips, 3, 0.01}, {"constants with offsets", constants_with_offsets},
            {"recorded lists", recorded_lists}, {"points", plain_points}, {"indirect work and answers", indirect_and_answers}, {"points to layers", points_to_layers}, {"every instruction", every_instruction, 1, 0.01}, {"compute", [](Device& d) { return compute(d, false); }}, {"indirect compute", [](Device& d) { return compute(d, true); }},
            {"2 fragments", [](Device& d) { return fragments(d, 2); }}, {"4 fragments", [](Device& d) { return fragments(d, 4); }}, {"8 fragments", [](Device& d) { return fragments(d, 8); }}, {"memory of the title", nullptr, 2, 0.002, memory_of_the_title}};
}
}  // namespace d3d11x_test
