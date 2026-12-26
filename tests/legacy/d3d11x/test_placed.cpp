// Resources in the game's memory over a renderer that only knows its own.
#include "common.hpp"
#include "nue_legacy/d3d11x/placed_gpu.hpp"
#include "nue_legacy/d3d11x/tiling.hpp"
#include <algorithm>
#include <atomic>
#include <cstring>
#include <map>
#include <mutex>
#include <thread>

using namespace nue::d3d11x;
using namespace d3d11x_test;

struct PlacedWorld {
    NullGpu gpu;
    PlacedGpu placed{gpu};
    Device device{placed};
    Scene scene{device};
};

TEST_CASE(constants_follow_the_memory) {
    PlacedWorld w;
    w.scene.scene();
    std::vector<std::byte> memory(256, std::byte{1});
    ResourceDesc d;
    d.width = 256; d.bind = BindConstantBuffer;
    const ResourceId r = w.device.create_placed(d, {memory});
    CHECK(bool(r));
    const ConstantRange range{r};
    Context& c = w.device.immediate();
    c.set_constant_buffers(Stage::Vertex, 0, {&range, 1});
    c.draw({3});
    CHECK_EQ(int(w.gpu.memory(r)[200]), 1);
    memory[200] = std::byte{9};                        // no call says so
    c.draw({3}); c.draw({3});
    CHECK_EQ(int(w.gpu.memory(r)[200]), 9);
    CHECK_EQ(w.placed.stats().constant_uploads, uint64_t(2));
    CHECK(!w.device.create_placed(d, Placement{}));
}

TEST_CASE(textures_lose_their_tiles) {
    PlacedWorld w;
    w.scene.scene();
    ResourceDesc d;
    d.kind = ResourceKind::Texture2D; d.width = 256; d.height = 128; d.mips = 3; d.format = Format::R8G8B8A8_UNORM; d.bind = BindShaderResource;
    tiling::Layout l;
    CHECK(tiling::compute(d, tiling::Thin2D, l));
    std::vector<std::byte> memory(l.size);
    std::vector<uint32_t> level0(256 * 128), level2(64 * 32);
    for (size_t i = 0; i < level0.size(); ++i) level0[i] = uint32_t(i * 7919);
    for (size_t i = 0; i < level2.size(); ++i) level2[i] = uint32_t(i * 104729);
    tiling::write_slice(l, 0, 0, 0, memory.data(), reinterpret_cast<const std::byte*>(level0.data()), 1024);
    const ResourceId r = w.device.create_placed(d, {memory, tiling::Thin2D});
    const ViewId v = w.device.create_view(r, ViewKind::ShaderResource);
    CHECK(r && v);
    const TranslatedShader* ps = w.device.describe(w.scene.ps);
    uint32_t slot = 0;
    for (const ShaderBinding& b : ps->bindings) if (b.kind == BindingKind::Texture) slot = b.slot;
    Context& c = w.device.immediate();
    c.set_shader_resources(Stage::Pixel, slot, {&v, 1});
    c.draw({3});
    CHECK(!std::memcmp(w.gpu.memory(r).data(), level0.data(), 1024 * 128));
    tiling::write_slice(l, 0, 2, 0, memory.data(), reinterpret_cast<const std::byte*>(level2.data()), 256);
    c.draw({3});
    const size_t at = subresource_layout(d, 2).offset;
    CHECK(std::memcmp(w.gpu.memory(r).data() + at, level2.data(), 256 * 32) != 0);   // nobody said that the memory changed
    w.placed.memory_changed();
    c.draw({3}); c.draw({3});
    CHECK(!std::memcmp(w.gpu.memory(r).data() + at, level2.data(), 256 * 32));
    CHECK_EQ(w.placed.stats().uploads, uint64_t(4)); CHECK_EQ(w.placed.stats().checks, uint64_t(2));
}

TEST_CASE(only_what_changed_is_looked_at) {
    PlacedWorld w;
    w.scene.scene();
    ResourceDesc d;
    d.kind = ResourceKind::Texture2D; d.width = d.height = 64; d.format = Format::R8G8B8A8_UNORM; d.bind = BindShaderResource;
    tiling::Layout l;
    CHECK(tiling::compute(d, tiling::Thin2D, l));
    ResourceDesc b;
    b.width = 131072; b.bind = BindVertexBuffer;
    std::vector<std::byte> memory(l.size + b.width, std::byte{1});
    const std::span<std::byte> texels{memory.data(), size_t(l.size)}, vertices{memory.data() + l.size, b.width};
    const ResourceId r = w.device.create_placed(d, {texels, tiling::Thin2D}), vb = w.device.create_placed(b, {vertices});
    const ViewId v = w.device.create_view(r, ViewKind::ShaderResource);
    CHECK(r && vb && v);
    uint32_t slot = 0;
    for (const ShaderBinding& s : w.device.describe(w.scene.ps)->bindings) if (s.kind == BindingKind::Texture) slot = s.slot;
    Context& c = w.device.immediate();
    const VertexBuffer input{vb, 16, 0};
    c.set_shader_resources(Stage::Pixel, slot, {&v, 1}); c.set_vertex_buffers(0, {&input, 1});
    const auto uploads = [&] { std::fill(memory.begin(), memory.end(), std::byte(uint8_t(memory[0]) + 1)); };
    const auto checks = [&] { const uint64_t before = w.placed.stats().checks; c.draw({3}); c.draw({3}); return w.placed.stats().checks - before; };
    CHECK_EQ(checks(), uint64_t(2));
    CHECK_EQ(checks(), uint64_t(0));
    uploads(); w.placed.buffers_changed();
    CHECK_EQ(checks(), uint64_t(1));
    CHECK_EQ(int(w.gpu.memory(vb)[9]), 2); CHECK_EQ(int(w.gpu.memory(r)[9]), 1);
    w.placed.memory_changed(texels.data() + 100, 4);
    CHECK_EQ(checks(), uint64_t(1));
    CHECK_EQ(int(w.gpu.memory(r)[9]), 2);
    w.placed.memory_changed(vertices.data(), b.width);
    CHECK_EQ(checks(), uint64_t(1));
    w.placed.memory_changed(memory.data() + memory.size(), 4096);
    CHECK_EQ(checks(), uint64_t(0));
    uploads();
    for (int i = 0; i < 300; ++i) w.placed.memory_changed(memory.data() + memory.size(), 4096);      // more than it remembers
    CHECK_EQ(checks(), uint64_t(2));
    CHECK_EQ(int(w.gpu.memory(r)[9]), 3);
    // A texture that stays the same is looked at once in a picture, and then the change shows in the next one.
    for (int i = 0; i < 8; ++i) { w.placed.memory_changed(); CHECK_EQ(checks(), uint64_t(2)); }
    w.placed.memory_changed();
    CHECK_EQ(checks(), uint64_t(1));
    uploads(); w.placed.memory_changed(); w.placed.present(r, 0);
    CHECK_EQ(checks(), uint64_t(2));
    CHECK_EQ(int(w.gpu.memory(r)[9]), 4);
    uploads(); w.placed.memory_changed();               // and one that changed is looked at every time
    CHECK_EQ(checks(), uint64_t(2));
    CHECK_EQ(int(w.gpu.memory(r)[9]), 5);
}

// A texture that was the same for long is looked at less often. What changes in it still has to show, also when nothing is bound or said to have changed again.
TEST_CASE(changes_of_steady_textures) {
    PlacedWorld w;
    w.scene.scene();
    ResourceDesc d;
    d.kind = ResourceKind::Texture2D; d.width = d.height = 64; d.format = Format::R8G8B8A8_UNORM; d.bind = BindShaderResource;
    tiling::Layout l;
    CHECK(tiling::compute(d, tiling::Thin2D, l));
    std::vector<std::byte> memory(l.size, std::byte{1});
    const ResourceId r = w.device.create_placed(d, {memory, tiling::Thin2D}), copy = w.device.create_resource(d);
    const ViewId v = w.device.create_view(r, ViewKind::ShaderResource);
    uint32_t slot = 0;
    for (const ShaderBinding& s : w.device.describe(w.scene.ps)->bindings) if (s.kind == BindingKind::Texture) slot = s.slot;
    Context& c = w.device.immediate();
    c.set_shader_resources(Stage::Pixel, slot, {&v, 1});
    const auto picture = [&] { w.placed.present(r, 0); c.draw({3}); };
    const auto rest = [&] { for (int i = 0; i < 200; ++i) { w.placed.memory_changed(); picture(); } };
    const auto fill = [&](int value) { std::ranges::fill(memory, std::byte(value)); };
    const auto shown = [&] { return int(w.gpu.memory(r)[9]); };
    rest();
    const uint64_t checks = w.placed.stats().checks;
    rest();
    CHECK_EQ(w.placed.stats().checks - checks, uint64_t(50));
    fill(2); w.placed.memory_changed();
    for (int i = 0; i < 4; ++i) picture();
    CHECK_EQ(shown(), 2);
    rest();
    c.draw({3});
    fill(3); w.placed.memory_changed(memory.data(), memory.size());     // it says which: at once
    c.draw({3});
    CHECK_EQ(shown(), 3);
    rest();
    fill(4); w.placed.memory_changed();                                 // a copy would keep the old texels
    c.copy_resource(copy, r);
    CHECK_EQ(int(w.gpu.memory(copy)[9]), 4);
    rest();
    fill(5); w.placed.memory_changed(memory.data(), UINT64_MAX);        // a range without an end is everything
    for (int i = 0; i < 4; ++i) picture();
    CHECK_EQ(shown(), 5);
}

TEST_CASE(a_draw_compares_the_constants_it_reads) {
    PlacedWorld w;
    w.scene.scene();
    std::vector<std::byte> memory(4096, std::byte{1});
    ResourceDesc d;
    d.width = 4096; d.bind = BindConstantBuffer;
    const ResourceId r = w.device.create_placed(d, {memory});
    Context& c = w.device.immediate();
    const auto draw = [&](uint32_t first) { const ConstantRange range{r, first, 16}; c.set_constant_buffers(Stage::Vertex, 0, {&range, 1}); c.draw({3}); };
    draw(0);
    memory[2048 + 5] = std::byte{2};
    draw(0);
    CHECK_EQ(w.placed.stats().constant_uploads, uint64_t(1));   // not in what it reads
    draw(128);
    CHECK_EQ(int(w.gpu.memory(r)[2048 + 5]), 2);
    memory[4095] = std::byte{3};
    draw(240);
    CHECK_EQ(int(w.gpu.memory(r)[4095]), 3); CHECK_EQ(w.placed.stats().constant_uploads, uint64_t(3));
}

TEST_CASE(filling_a_depth_plane_clears_it) {
    PlacedWorld w;
    ResourceDesc d;
    d.kind = ResourceKind::Texture2D; d.width = d.height = 1024; d.format = Format::R32_TYPELESS; d.bind = BindShaderResource | BindDepthStencil;
    tiling::Layout l;
    CHECK(tiling::compute(d, tiling::Depth2D0, l));
    std::vector<std::byte> memory(l.size + 64);
    const ResourceId r = w.device.create_placed(d, {memory, tiling::Depth2D0});
    ViewDesc v;
    v.kind = ViewKind::DepthStencil; v.format = Format::D32_FLOAT;
    CHECK(bool(w.device.create_view(r, v)));
    uint64_t calls = w.gpu.calls();
    CHECK(w.placed.fill_depth(memory.data() + l.planes[1].offset, l.planes[1].size, 0xfffffff0)); CHECK_EQ(w.gpu.calls(), calls);       // HTILE: nothing to do
    CHECK(w.placed.fill_depth(memory.data(), l.planes[0].size, 0x3f800000)); CHECK_EQ(w.gpu.calls(), calls + 1);
    CHECK(!w.placed.fill_depth(memory.data() + l.size, 64, 0)); CHECK(!w.placed.fill_depth(&calls, 8, 0));
    CHECK_EQ(w.placed.stats().uploads, uint64_t(0));
}

// Depth is drawn through one texture and read through another in the same memory.
TEST_CASE(depth_textures_in_the_same_memory_are_one) {
    PlacedWorld w;
    ResourceDesc d;
    d.kind = ResourceKind::Texture2D; d.width = d.height = 64; d.format = Format::R32_TYPELESS; d.bind = BindShaderResource | BindDepthStencil;
    tiling::Layout l;
    CHECK(tiling::compute(d, tiling::Depth2D0, l));
    std::vector<std::byte> memory(l.size);
    const Placement where{memory, tiling::Depth2D0};
    ResourceId drawn = w.device.create_placed(d, where);
    const ResourceId read = w.device.create_placed(d, where);
    ResourceDesc sd = d;
    sd.usage = Usage::Staging; sd.bind = 0; sd.cpu_access = 0x20000;
    const ResourceId out = w.device.create_resource(sd);
    CHECK(drawn && read && out);
    Context& c = w.device.immediate();
    const auto fill = [&](ResourceId to, float value) {
        const std::vector<float> px(64 * 64, value);
        c.update(to, 0, nullptr, {{reinterpret_cast<const std::byte*>(px.data()), px.size() * 4}, 256, 0});
    };
    const auto first = [&](ResourceId from) {
        c.copy_resource(out, from);
        float v;
        std::memcpy(&v, w.gpu.memory(out).data(), 4);
        return v;
    };
    fill(drawn, 0.25f);
    CHECK_EQ(first(read), 0.25f);
    ViewDesc v;
    v.kind = ViewKind::DepthStencil; v.format = Format::D32_FLOAT;
    CHECK(bool(w.device.create_view(drawn, v)));
    CHECK(w.placed.fill_depth(memory.data(), l.planes[0].size, 0x3f800000));    // clears through the view of either
    // It stays until the last of them goes, also when the number of the first one is given to another texture.
    w.device.destroy(drawn);
    c.flush();
    ResourceDesc other = d;
    other.width = 32;
    drawn = w.device.create_placed(other, where);
    CHECK(bool(drawn));
    const std::vector<float> small(32 * 32, 0.5f);
    c.update(drawn, 0, nullptr, {{reinterpret_cast<const std::byte*>(small.data()), small.size() * 4}, 128, 0});
    CHECK_EQ(first(read), 0.25f);
}

// The depth textures of a frame take turns in the console's fast memory, and the one that is only drawn to may be made first.
TEST_CASE(depth_textures_that_take_turns) {
    struct Clears : NullGpu {
        std::vector<uint32_t> views;
        uint32_t copies = 0;
        void clear_depth(ViewId v, uint32_t f, float d, uint8_t s) override { views.push_back(v.id); NullGpu::clear_depth(v, f, d, s); }
        void copy_resource(ResourceId d, ResourceId s) override { ++copies; NullGpu::copy_resource(d, s); }
    } gpu;
    PlacedGpu placed{gpu};
    Device device{placed};
    ResourceDesc d;
    d.kind = ResourceKind::Texture2D; d.width = d.height = 64; d.format = Format::D32_FLOAT; d.bind = BindDepthStencil;
    ResourceDesc shadow = d, typeless = d;
    shadow.width = shadow.height = 128;
    typeless.format = Format::R32_TYPELESS; typeless.bind |= BindShaderResource;
    tiling::Layout l;
    CHECK(tiling::compute(shadow, tiling::Depth2D0, l));
    std::vector<std::byte> memory(l.size);
    const Placement where{memory, tiling::Depth2D0};
    const ResourceId drawn = device.create_placed(d, where), between = device.create_placed(shadow, where), read = device.create_placed(typeless, where);
    ViewDesc v;
    v.kind = ViewKind::DepthStencil; v.format = Format::D32_FLOAT;
    const ViewId a = device.create_view(drawn, v), b = device.create_view(read, v), c = device.create_view(between, v);
    v.kind = ViewKind::ShaderResource; v.format = Format::R32_FLOAT;
    CHECK(drawn && between && read && a && b && c && device.create_view(read, v));
    Context& k = device.immediate();
    const std::vector<float> px(64 * 64, 0.75f);
    k.update(drawn, 0, nullptr, {{reinterpret_cast<const std::byte*>(px.data()), px.size() * 4}, 256, 0});
    ResourceDesc sd = d;
    sd.usage = Usage::Staging; sd.bind = 0; sd.cpu_access = 0x20000;
    const ResourceId out = device.create_resource(sd);
    k.copy_resource(out, read);
    float seen = 0;
    std::memcpy(&seen, gpu.memory(out).data(), 4);
    CHECK_EQ(seen, 0.75f); CHECK_EQ(gpu.copies, 1u);
    k.copy_resource(read, drawn);                               // onto itself: nothing to do, and no renderer could
    CHECK_EQ(gpu.copies, 1u);
    // A fill clears each of them once, and still does when the view that was made last is gone.
    CHECK(placed.fill_depth(memory.data(), l.planes[0].size, 0x3f800000));
    CHECK_EQ(gpu.views.size(), size_t(2));
    device.destroy(b);
    device.present({}, 0);
    gpu.views.clear();
    CHECK(placed.fill_depth(memory.data(), l.planes[0].size, 0x3f800000));
    CHECK_EQ(gpu.views.size(), size_t(2)); CHECK(std::find(gpu.views.begin(), gpu.views.end(), a.id) != gpu.views.end());
}

TEST_CASE(levels_given_back_are_left_alone) {
    PlacedWorld w;
    w.scene.scene();
    ResourceDesc d;
    d.kind = ResourceKind::Texture2D; d.width = 256; d.height = 128; d.mips = 3; d.format = Format::R8G8B8A8_UNORM; d.bind = BindShaderResource;
    tiling::Layout l;
    CHECK(tiling::compute(d, tiling::Thin2D, l));
    std::vector<std::byte> memory(l.size, std::byte{5});
    const std::byte* gone = nullptr;                    // from here on nothing may be read before `end`
    uint64_t end = 0;
    w.placed.set_hold_memory([&](const void* m, uint64_t bytes, const std::function<void()>& use) {
        const auto* at = static_cast<const std::byte*>(m);
        if (gone && at < gone + end && at + bytes > gone) return false;
        use();
        return true;
    });
    const ResourceId r = w.device.create_placed(d, {memory, tiling::Thin2D});
    const ViewId v = w.device.create_view(r, ViewKind::ShaderResource);
    uint32_t slot = 0;
    for (const ShaderBinding& b : w.device.describe(w.scene.ps)->bindings) if (b.kind == BindingKind::Texture) slot = b.slot;
    Context& c = w.device.immediate();
    c.set_shader_resources(Stage::Pixel, slot, {&v, 1});
    gone = memory.data() + l.planes[0].levels[0].offset; end = l.planes[0].levels[0].slice_bytes;
    c.draw({3});
    const size_t second = subresource_layout(d, 1).offset;
    CHECK_EQ(int(w.gpu.memory(r)[0]), 0); CHECK_EQ(int(w.gpu.memory(r)[second]), 5);
    CHECK_EQ(w.placed.stats().uploads, uint64_t(2)); CHECK_EQ(w.placed.stats().absent, uint64_t(1));
    gone = nullptr;                                     // it is there again, and the title says so
    w.placed.memory_changed();
    c.draw({3});
    CHECK_EQ(int(w.gpu.memory(r)[0]), 5); CHECK_EQ(w.placed.stats().uploads, uint64_t(3));
}

// Titles make a texture with all its levels, and load the large ones later or never.
TEST_CASE(levels_that_are_not_loaded_are_not_seen) {
    struct Views : NullGpu {
        std::map<uint32_t, ViewDesc> views;
        bool create_view(ViewId id, ResourceId r, const ViewDesc& d) override { views[id.id] = d; return NullGpu::create_view(id, r, d); }
    } gpu;
    PlacedGpu placed{gpu};
    Device device{placed};
    Scene scene{device};
    scene.scene();
    ResourceDesc d;
    d.kind = ResourceKind::Texture2D; d.width = 256; d.height = 128; d.mips = 4; d.format = Format::R8G8B8A8_UNORM; d.bind = BindShaderResource;
    tiling::Layout l;
    CHECK(tiling::compute(d, tiling::Thin2D, l));
    std::vector<std::byte> memory(l.size, std::byte{0});
    const auto load = [&](uint32_t level) { std::memset(memory.data() + l.planes[0].levels[level].offset, 7, l.planes[0].levels[level].slice_bytes); placed.memory_changed(); };
    uint32_t there = 1;                                 // the finest level the game has memory for
    placed.set_hold_memory([&](const void* m, uint64_t, const std::function<void()>& use) {
        if (there && static_cast<const std::byte*>(m) < memory.data() + l.planes[0].levels[there].offset) return false;
        use();
        return true;
    });
    const ResourceId r = device.create_placed(d, {memory, tiling::Thin2D});
    const ViewId all = device.create_view(r, ViewKind::ShaderResource);
    ViewDesc top;
    top.format = d.format; top.first_mip = 0; top.mips = 1;
    const ViewId one = device.create_view(r, top);
    uint32_t slot = 0;
    for (const ShaderBinding& b : device.describe(scene.ps)->bindings) if (b.kind == BindingKind::Texture) slot = b.slot;
    Context& c = device.immediate();
    c.set_shader_resources(Stage::Pixel, slot, {&all, 1});
    const auto sees = [&](uint32_t first) { c.draw({3}); const ViewDesc& v = gpu.views[all.id]; return v.first_mip == first && v.mips == 4 - first; };
    load(2); load(3);
    CHECK(sees(2));                                     // level 1 is there, with nothing in it
    CHECK(gpu.views[one.id].first_mip == 0 && gpu.views[one.id].mips == 1);
    const ViewId late = device.create_view(r, ViewKind::ShaderResource);
    CHECK_EQ(gpu.views[late.id].first_mip, 2u);
    load(1);
    CHECK(sees(1));
    there = 0; load(0);
    CHECK(sees(0));
    there = 1; placed.memory_changed();                 // given back: the renderer still has it
    CHECK(sees(0));
    CHECK_EQ(device.describe(all)->first_mip, 0u);      // the title does not notice
}

// What is really empty, or nearly, is not taken for a level that was not loaded.
TEST_CASE(empty_levels_and_layers) {
    struct Views : NullGpu {
        std::map<uint32_t, ViewDesc> views;
        bool create_view(ViewId id, ResourceId r, const ViewDesc& d) override { views[id.id] = d; return NullGpu::create_view(id, r, d); }
    } gpu;
    PlacedGpu placed{gpu};
    Device device{placed};
    Scene scene{device};
    scene.scene();
    uint32_t slot = 0;
    for (const ShaderBinding& b : device.describe(scene.ps)->bindings) if (b.kind == BindingKind::Texture) slot = b.slot;
    Context& c = device.immediate();
    ResourceDesc d;
    d.kind = ResourceKind::Texture2D; d.width = d.height = 1024; d.mips = 3; d.format = Format::R8G8B8A8_UNORM; d.bind = BindShaderResource;
    const auto level = [&](tiling::Layout& l, std::vector<std::byte>& m, uint32_t mip, uint32_t layer) { const tiling::Level& x = l.planes[0].levels[mip]; return std::span(m).subspan(size_t(x.offset + x.slice_bytes * layer), size_t(x.slice_bytes)); };
    const auto first = [&](ViewId v) { c.set_shader_resources(Stage::Pixel, slot, {&v, 1}); c.draw({3}); return gpu.views[v.id].first_mip; };

    // One texel in a large level, where samples do not see it.
    tiling::Layout l;
    CHECK(tiling::compute(d, tiling::Thin2D, l));
    std::vector<std::byte> memory(l.size);
    for (const uint32_t mip : {1u, 2u}) std::ranges::fill(level(l, memory, mip, 0), std::byte{7});
    level(l, memory, 0, 0)[1234564] = std::byte{1};
    const ResourceId sparse = device.create_placed(d, {memory, tiling::Thin2D});
    CHECK_EQ(first(device.create_view(sparse, ViewKind::ShaderResource)), 0u);

    // The same texel, written after the level was seen empty: found within as many looks as there are parts of 64 KiB, of which there is one in four pictures.
    std::vector<std::byte> later = memory;
    level(l, later, 0, 0)[1234564] = std::byte{0};
    const ResourceId filled = device.create_placed(d, {later, tiling::Thin2D});
    const ViewId v = device.create_view(filled, ViewKind::ShaderResource);
    CHECK_EQ(first(v), 1u);
    level(l, later, 0, 0)[1234564] = std::byte{1};
    uint32_t pictures = 0;
    do { placed.memory_changed(); placed.present(filled, 0); } while (first(v) && ++pictures < 1000);
    CHECK(pictures <= l.planes[0].levels[0].slice_bytes / 65536 * 4);
    uint32_t texels = 0;
    for (const std::byte x : gpu.memory(filled).first(1024 * 1024 * 4)) texels += x != std::byte{0};
    CHECK_EQ(texels, 1u);                                       // and the renderer has it

    // When the title says that it wrote there, all of it is read.
    std::vector<std::byte> told = memory;
    level(l, told, 0, 0)[1234564] = std::byte{0};
    const ViewId t = device.create_view(device.create_placed(d, {told, tiling::Thin2D}), ViewKind::ShaderResource);
    CHECK_EQ(first(t), 1u);
    level(l, told, 0, 0)[1234564] = std::byte{1};
    placed.memory_changed(told.data(), told.size());
    CHECK_EQ(first(t), 0u);

    // An array: a layer that is empty in all its levels does not hide the others, and one without its large level does.
    d.width = d.height = 256; d.layers = 3;
    CHECK(tiling::compute(d, tiling::Thin2D, l));
    std::vector<std::byte> layers(l.size);
    for (uint32_t mip = 0; mip < 3; ++mip) for (const uint32_t layer : {0u, 2u}) if (mip || !layer) std::ranges::fill(level(l, layers, mip, layer), std::byte{7});
    const ViewId a = device.create_view(device.create_placed(d, {layers, tiling::Thin2D}), ViewKind::ShaderResource);
    CHECK_EQ(first(a), 1u);
    std::ranges::fill(level(l, layers, 0, 2), std::byte{7});
    placed.memory_changed();
    CHECK_EQ(first(a), 0u);
}

// Views are made on other threads while the one that draws makes them again from another level.
TEST_CASE(views_made_while_levels_arrive) {
    struct Views : NullGpu {                                    // like the renderer: a view that is there twice, or is not there when it is drawn with, is a mistake
        std::mutex mutex;
        std::map<uint32_t, ViewDesc> views;
        std::atomic<uint32_t> mistakes{0};
        ViewId drawn;
        bool create_view(ViewId id, ResourceId r, const ViewDesc& d) override { { std::lock_guard lock(mutex); mistakes += !views.emplace(id.id, d).second; } return NullGpu::create_view(id, r, d); }
        void destroy(ObjectKind::Value k, uint32_t id) override { if (k == ObjectKind::View) { std::lock_guard lock(mutex); mistakes += !views.erase(id); } NullGpu::destroy(k, id); }
        void draw(const PipelineState& s, uint32_t dirty, const DrawArgs& x) override { { std::lock_guard lock(mutex); mistakes += !views.count(drawn.id); } NullGpu::draw(s, dirty, x); }
    } gpu;
    PlacedGpu placed{gpu};
    Device device{placed};
    Scene scene{device};
    scene.scene();
    uint32_t slot = 0;
    for (const ShaderBinding& b : device.describe(scene.ps)->bindings) if (b.kind == BindingKind::Texture) slot = b.slot;
    ResourceDesc d;
    d.kind = ResourceKind::Texture2D; d.width = d.height = 64; d.mips = 3; d.format = Format::R8G8B8A8_UNORM; d.bind = BindShaderResource;
    tiling::Layout l;
    CHECK(tiling::compute(d, tiling::Thin2D, l));
    std::vector<std::byte> memory(l.size, std::byte{7});
    const ResourceId r = device.create_placed(d, {memory, tiling::Thin2D});
    const ViewId v = gpu.drawn = device.create_view(r, ViewKind::ShaderResource);
    device.immediate().set_shader_resources(Stage::Pixel, slot, {&v, 1});
    std::atomic<bool> stop{false};
    std::atomic<uint32_t> made{0};
    std::vector<std::vector<ViewId>> kept(3);
    std::vector<std::thread> threads;
    for (auto& mine : kept) threads.emplace_back([&] {
        while (!stop) {
            const ViewId x = device.create_view(r, ViewKind::ShaderResource);
            ++made;
            if (mine.size() < 40) mine.push_back(x); else { device.destroy(x); std::this_thread::yield(); }
        }
    });
    uint32_t finest = 0;
    for (uint32_t i = 0; i < 300 || made < 300; ++i) {
        finest = i % 3;
        for (uint32_t mip = 0; mip < 3; ++mip) std::memset(memory.data() + l.planes[0].levels[mip].offset, mip < finest ? 0 : 7, l.planes[0].levels[mip].slice_bytes);
        placed.memory_changed();
        device.immediate().draw({3});
        device.present({}, 0);                                  // where views that were destroyed go
    }
    stop = true;
    for (std::thread& t : threads) t.join();
    CHECK_EQ(gpu.mistakes.load(), 0u);
    uint32_t wrong = gpu.views[v.id].first_mip != finest;
    for (const auto& mine : kept) for (const ViewId x : mine) wrong += gpu.views[x.id].first_mip != finest;
    CHECK_EQ(wrong, 0u);
}

TEST_MAIN_BEGIN
RUN(constants_follow_the_memory);
RUN(textures_lose_their_tiles);
RUN(levels_given_back_are_left_alone);
RUN(only_what_changed_is_looked_at);
RUN(changes_of_steady_textures);
RUN(a_draw_compares_the_constants_it_reads);
RUN(filling_a_depth_plane_clears_it); RUN(levels_that_are_not_loaded_are_not_seen); RUN(depth_textures_in_the_same_memory_are_one);
RUN(depth_textures_that_take_turns);
RUN(empty_levels_and_layers);
RUN(views_made_while_levels_arrive);
TEST_MAIN_END
