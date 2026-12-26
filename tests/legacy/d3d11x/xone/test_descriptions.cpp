// What GetDesc answers. Where a title leaves something for Direct3D to fill in (no number of mips, "all of them", no format), it gets back what was chosen, and uses it.
// The expected numbers are those of Direct3D 11 on Windows for the same descriptions.
#include "title.hpp"
#include "nue_legacy/d3d11x/tiling.hpp"
#include <algorithm>

using namespace d3d11x_test;

static constexpr uint32_t kRgba = 28, kColour = BindShaderResource | BindRenderTarget | BindUnorderedAccess;
static constexpr void* kNone = nullptr;

template <class D> static bool equal(const D& a, const D& b) { return !std::memcmp(&a, &b, sizeof a); }

// Creates it both ways, in memory of the layer and in memory of the title, and compares what each says with what was asked for and `mips`. Returns the first one.
template <class D> static void* texture(Title& t, unsigned slot, unsigned placed_slot, D d, uint32_t mips) {
    static std::vector<std::vector<std::byte>> memory;                  // a placed texture reads it while it lives
    D want = d, seen;
    want.mips = mips;
    void* made = t.create(slot, &d, kNone);
    std::memset(&seen, 0xcd, sizeof seen);
    t.method(made, 12, &seen);
    CHECK_EQ(seen.mips, mips); CHECK(equal(seen, want));
    tiling::Layout zero, full;
    CHECK(tiling::compute(xo::convert(d), tiling::Thin1D, zero) && tiling::compute(xo::convert(want), tiling::Thin1D, full));
    CHECK_EQ(zero.size, full.size); CHECK_EQ(zero.levels, mips);
    memory.emplace_back(size_t(full.size));
    void* placed = t.create(placed_slot, &d, uint32_t(tiling::Thin1D), 0u, memory.back().data());
    t.method(placed, 12, &seen);
    CHECK(equal(seen, want));
    t.release(placed);
    return made;
}
static void* texture_1d(Title& t, uint32_t width, uint32_t layers, uint32_t mips) { return texture(t, 4, 63, xo::Texture1DDescAbi{width, 0, layers, kRgba, 0, kColour, 0, 0, 0, 0}, mips); }
static void* texture_2d(Title& t, uint32_t width, uint32_t height, uint32_t layers, uint32_t misc, uint32_t mips) {
    return texture(t, 5, 64, xo::Texture2DDescAbi{width, height, 0, layers, kRgba, 1, 0, 0, kColour, 0, misc, 0, 0}, mips);
}
static void* texture_3d(Title& t, uint32_t width, uint32_t height, uint32_t depth, uint32_t mips) {
    return texture(t, 6, 65, xo::Texture3DDescAbi{width, height, depth, 0, kRgba, 0, kColour, 0, 0, 0, 0}, mips);
}
// A view of everything from `d` on, and what it says about itself.
static void view(Title& t, unsigned slot, void* resource, const xo::ViewDescAbi& d, const xo::ViewDescAbi& want) {
    xo::ViewDescAbi seen{};
    void* v = t.create(slot, resource, &d);
    t.method(v, 9, &seen);
    CHECK_EQ(seen.format, want.format); CHECK_EQ(seen.dim, want.dim);
    for (int i = 0; i < (slot == 8 || slot == 9 ? 3 : 4); ++i) CHECK_EQ(seen.a[i], want.a[i]);
    t.release(v);
}

TEST_CASE(textures_without_a_number_of_mips) {
    Title t;
    t.release(texture_1d(t, 100, 1, 7)); t.release(texture_1d(t, 64, 3, 7));
    t.release(texture_2d(t, 100, 60, 1, 0, 7)); t.release(texture_2d(t, 60, 300, 3, 0, 9)); t.release(texture_2d(t, 1, 1, 1, 0, 1));
    t.release(texture_2d(t, 32, 32, 6, MiscTextureCube, 6)); t.release(texture_2d(t, 32, 32, 12, MiscTextureCube, 6));
    t.release(texture_3d(t, 32, 16, 40, 6)); t.release(texture_3d(t, 32, 16, 4, 6));

    xo::Texture2DDescAbi some{256, 256, 3, 1, kRgba, 1, 0, 0, kColour, 0, 0x60000, 0x1000, 0x2000}, seen{};     // a number that was given stays, and so do the console's fields
    void* x = t.create(5, &some, kNone);
    t.method(x, 12, &seen);
    CHECK(equal(seen, some));
    t.release(x);
}

// A title asks how many mips there are and makes a view of that many.
TEST_CASE(a_view_of_the_mips_that_were_reported) {
    Title t;
    void* x = texture_2d(t, 128, 64, 1, 0, 8);
    xo::Texture2DDescAbi d{};
    t.method(x, 12, &d);
    view(t, 7, x, {kRgba, 4, {0, d.mips}}, {kRgba, 4, {0, 8}});
    view(t, 7, x, {kRgba, 4, {7, 1}}, {kRgba, 4, {7, 1}});
    t.release(x);
}

TEST_CASE(initial_data_for_every_mip) {
    Title t; Direct d;
    std::vector<uint32_t> texels(16 * 8, 0x11223344);
    std::vector<xo::SubresourceDataAbi> given; std::vector<SubresourceData> direct;
    ResourceDesc r;
    r.kind = ResourceKind::Texture2D; r.width = 16; r.height = 8; r.layers = 2; r.mips = 5; r.format = Format(kRgba); r.bind = kColour;
    for (uint32_t i = 0; i < 10; ++i) {
        const SubresourceLayout l = subresource_layout(r, i);
        given.push_back({reinterpret_cast<const std::byte*>(texels.data()), l.row_pitch, l.slice_pitch});
        direct.push_back({std::as_bytes(std::span(texels)).first(l.size), l.row_pitch, l.slice_pitch});
    }
    const xo::Texture2DDescAbi a{16, 8, 0, 2, kRgba, 1, 0, 0, kColour, 0, 0, 0, 0};
    void* x = t.create(5, &a, given.data());
    CHECK(d.device.create_resource(r, direct));
    CHECK_EQ(t.gpu.calls(), d.gpu.calls()); CHECK_EQ(t.gpu.hash(), d.gpu.hash());
    t.release(x);
}

TEST_CASE(views_of_all_there_is) {
    Title t;
    constexpr unsigned srv = 7, uav = 8, rtv = 9, dsv = 10;
    void *line = texture_1d(t, 64, 3, 7), *plain = texture_2d(t, 100, 60, 1, 0, 7), *array = texture_2d(t, 100, 60, 3, 0, 7), *cubes = texture_2d(t, 32, 32, 12, MiscTextureCube, 6),
         *volume = texture_3d(t, 32, 16, 40, 6);
    view(t, srv, line, {0, 3, {1, kAll, 1, kAll}}, {kRgba, 3, {1, 6, 1, 2}});
    view(t, rtv, line, {0, 3, {0, 0, kAll}}, {kRgba, 3, {0, 0, 3}});
    view(t, srv, plain, {0, 4, {2, kAll}}, {kRgba, 4, {2, 5}});
    view(t, srv, array, {0, 5, {1, kAll, 1, kAll}}, {kRgba, 5, {1, 6, 1, 2}});
    view(t, rtv, array, {0, 5, {1, 1, kAll}}, {kRgba, 5, {1, 1, 2}});
    view(t, uav, array, {0, 5, {1, 1, kAll}}, {kRgba, 5, {1, 1, 2}});
    view(t, srv, cubes, {0, 9, {0, kAll}}, {kRgba, 9, {0, 6}});
    view(t, srv, cubes, {0, 10, {0, kAll, 0, kAll}}, {kRgba, 10, {0, 6, 0, 2}});
    view(t, srv, volume, {0, 8, {0, kAll}}, {kRgba, 8, {0, 6}});
    view(t, rtv, volume, {0, 8, {1, 3, kAll}}, {kRgba, 8, {1, 3, 17}});
    view(t, uav, volume, {0, 8, {1, 2, kAll}}, {kRgba, 8, {1, 2, 18}});
    for (void* x : {line, plain, array, cubes, volume}) t.release(x);

    const xo::Texture2DDescAbi d{100, 60, 1, 3, 45, 1, 0, 0, BindDepthStencil, 0, 0, 0, 0}, m{64, 64, 1, 2, kRgba, 4, 0, 0, BindShaderResource | BindRenderTarget, 0, 0, 0, 0};
    void *depth = t.create(5, &d, kNone), *samples = t.create(5, &m, kNone);
    view(t, dsv, depth, {0, 4, {1, 0, 1, kAll}}, {45, 4, {1, 0, 1, 2}});              // the first number: read-only depth
    view(t, srv, samples, {0, 7, {1, kAll}}, {kRgba, 7, {1, 1}});
    view(t, rtv, samples, {0, 7, {0, kAll}}, {kRgba, 7, {0, 2}});
    t.release(depth); t.release(samples);

    void* bytes = nullptr;                                                            // what was said stays: the format of a raw view, the kind of a buffer view
    const xo::BufferDescAbi b{256, 0, BindShaderResource | BindUnorderedAccess, 0, MiscRawViews, 0, 0, 0};
    bytes = t.create(3, &b, kNone);
    view(t, srv, bytes, {39, 11, {4, 60, 1}}, {39, 11, {4, 60, 1}});
    view(t, uav, bytes, {39, 1, {0, 64, 1}}, {39, 1, {0, 64, 1}});
    view(t, srv, bytes, {42, 11, {0, 64, 0}}, {42, 11, {0, 64, 0}});
    t.release(bytes);
}

TEST_CASE(blend_states) {
    Title t;
    xo::BlendDescAbi d{0, 0, {{1, 5, 6, 1, 2, 1, 1, 7, {}}, {0, 3, 4, 2, 3, 4, 2, 15, {}}}}, seen{};
    void* b = t.create(20, &d);
    t.method(b, 8, &seen);
    for (const xo::TargetBlendAbi& x : seen.targets) CHECK(equal(x, d.targets[0]));   // one for all targets
    t.release(b);
    d.independent = 1;
    b = t.create(20, &d);
    t.method(b, 8, &seen);
    CHECK(equal(seen, d));
    t.release(b);
}

TEST_MAIN_BEGIN
    RUN(textures_without_a_number_of_mips);
    RUN(a_view_of_the_mips_that_were_reported);
    RUN(initial_data_for_every_mip);
    RUN(views_of_all_there_is);
    RUN(blend_states);
TEST_MAIN_END
