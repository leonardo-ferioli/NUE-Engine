// The textures of the stages in the renderer: what arrives there of each kind, which ones are the same, and which ones go.
#include "test_texture_scene.hpp"

#include "texture/swizzle.hpp"

using namespace xbox_test;

namespace {
constexpr uint32_t kSignedRed = 2u << 28, kSignedAll = 15u << 28;

// A picture of A8R8G8B8 in Morton order whose pixels say where they are.
uint32_t mark(uint32_t x, uint32_t y, uint32_t z, uint32_t level, uint32_t face) { return 0xFF000000 | face << 20 | level << 16 | z << 12 | y << 6 | x; }
uint32_t put_marked(TextureScene& t, uint32_t address, uint32_t width, uint32_t height, uint32_t depth, uint32_t level, uint32_t face) {
    const gfx::SwizzleMasks m = gfx::swizzle_masks(width, height, depth);
    for (uint32_t z = 0; z < depth; ++z) for (uint32_t y = 0; y < height; ++y) for (uint32_t x = 0; x < width; ++x)
        t.ram.write32(address + 4 * gfx::swizzled_index(m, x, y, z), mark(x, y, z, level, face));
    return width * height * depth * 4;
}
unsigned not_marked(const TextureScene& t, d3d::ViewId view, uint32_t width, uint32_t height, uint32_t depth, uint32_t level, uint32_t face) {
    unsigned wrong = 0;
    for (uint32_t z = 0; z < depth; ++z) for (uint32_t y = 0; y < height; ++y) for (uint32_t x = 0; x < width; ++x) wrong += t.gpu.pixel(view, x, y, z, level, face) != mark(x, y, z, level, face);
    return wrong;
}
bool said(const TextureScene& t, const char* part) {
    for (const std::string& line : t.logged) if (line.find(part) != std::string::npos) return true;
    return false;
}

struct Targets final : gfx::SurfaceSource {
    d3d::ViewId view;
    uint32_t at = 0, asked = 0, width = 0, height = 0, format = 0;
    d3d::ViewId as_texture(uint32_t physical, uint32_t w, uint32_t h, uint32_t f) override {
        ++asked;
        width = w; height = h; format = f;
        return physical == at ? view : d3d::ViewId{};
    }
};
}  // namespace

TEST_CASE(a_stage_that_is_off) {
    TextureScene t;
    StageWords{.address = 0x1000, .on = false}.put(t.state, 0);
    const gfx::TextureCache::Bound b = t.cache->bind(t.state, 0);
    CHECK(!b.view && !b.sampler && t.gpu.uploads() == 0 && t.gpu.samplers.empty());
}
TEST_CASE(one_texture) {
    TextureScene t;
    put_marked(t, 0x2000, 32, 8, 1, 0, 0);
    const StageWords words{.address = 0x2000, .log_width = 5, .log_height = 3};
    const d3d::ViewId view = t.bind(words);
    CHECK_EQ(not_marked(t, view, 32, 8, 1, 0, 0), 0u);
    CHECK_EQ(t.gpu.created, 1u);
    CHECK(t.bind(words) == view && t.bind(words, 3) == view);       // also at another stage
    t.cache->end_frame();
    CHECK(t.bind(words) == view);
    CHECK(t.gpu.uploads() == 1 && t.gpu.samplers.size() == 1);
    CHECK(t.gpu.resource_of(view).bind == d3d::BindShaderResource);

    StageWords other = words;                                       // the same bytes read in another way are another texture
    other.number = 0x07;
    CHECK(t.bind(other) != view);
    other = words;
    other.log_width = 4;
    CHECK(t.bind(other) != view);
    CHECK_EQ(t.gpu.created, 3u);
    CHECK(t.cache->statistics().textures == 3 && t.cache->statistics().bytes == 32 * 8 * 4 * 2 + 16 * 8 * 4);
}
TEST_CASE(levels) {
    TextureScene t;
    uint32_t at = 0x3000;
    for (uint32_t n = 0; n < 5; ++n) at += put_marked(t, at, 16u >> n, std::max(8u >> n, 1u), 1, n, 0);
    const d3d::ViewId view = t.bind({.address = 0x3000, .log_width = 4, .log_height = 3, .levels = 5});
    CHECK_EQ(t.gpu.resource_of(view).mips, 5u);
    for (uint32_t n = 0; n < 5; ++n) CHECK_EQ(not_marked(t, view, 16u >> n, std::max(8u >> n, 1u), 1, n, 0), 0u);
}
TEST_CASE(cube) {
    TextureScene t;
    for (uint32_t face = 0; face < 6; ++face) {
        uint32_t at = 0x4000 + face * 128;                          // 64 + 16 + 4 bytes, and the next face at 128
        for (uint32_t n = 0; n < 3; ++n) at += put_marked(t, at, 4u >> n, 4u >> n, 1, n, face);
    }
    const d3d::ViewId view = t.bind({.address = 0x4000, .log_width = 2, .log_height = 2, .levels = 3, .cube = true});
    CHECK(t.gpu.resource_of(view).layers == 6 && t.gpu.views.at(view.id).desc.dim == d3d::ViewDim::Cube);
    for (uint32_t face = 0; face < 6; ++face) for (uint32_t n = 0; n < 3; ++n) CHECK_EQ(not_marked(t, view, 4u >> n, 4u >> n, 1, n, face), 0u);
}
TEST_CASE(volume) {
    TextureScene t;
    uint32_t at = 0x5000;
    for (uint32_t n = 0; n < 4; ++n) at += put_marked(t, at, 8u >> n, 8u >> n, std::max(4u >> n, 1u), n, 0);
    const d3d::ViewId view = t.bind({.address = 0x5000, .log_width = 3, .log_height = 3, .log_depth = 2, .levels = 4, .dimensions = 3});
    CHECK(t.gpu.resource_of(view).kind == d3d::ResourceKind::Texture3D && t.gpu.views.at(view.id).desc.dim == d3d::ViewDim::Texture3D);
    for (uint32_t n = 0; n < 4; ++n) CHECK_EQ(not_marked(t, view, 8u >> n, 8u >> n, std::max(4u >> n, 1u), n, 0), 0u);
}
TEST_CASE(rows) {
    TextureScene t;
    for (uint32_t y = 0; y < 7; ++y) for (uint32_t x = 0; x < 13; ++x) t.put(0x6000 + y * 64 + x * 2, uint16_t(y << 11 | x));
    const d3d::ViewId view = t.bind({.address = 0x6000, .number = 0x11, .width = 13, .height = 7, .pitch = 64});
    CHECK(t.gpu.resource_of(view).width == 13 && t.gpu.resource_of(view).height == 7);
    unsigned wrong = 0;
    for (uint32_t y = 0; y < 7; ++y) for (uint32_t x = 0; x < 13; ++x) wrong += t.gpu.pixel(view, x, y) != (0xFF000000 | (y << 3 | y >> 2) << 16 | (x << 3 | x >> 2));
    CHECK_EQ(wrong, 0u);
}
TEST_CASE(compressed) {
    TextureScene t;
    t.fill(0x7000, 64, 5);                                          // 16 x 16 of DXT1: 128 bytes, and its smaller levels
    const StageWords words{.address = 0x7000, .number = 0x0C, .log_width = 4, .log_height = 4, .levels = 5};
    const d3d::ViewId view = t.bind(words);
    const std::span<const std::byte> there = t.gpu.memory(t.gpu.views.at(view.id).resource);
    CHECK(there.size() == 128 + 32 + 3 * 8 && std::memcmp(there.data(), t.ram.at(0x7000, 4096), there.size()) == 0);

    TextureScene plain(1u << 20, {.blocks = false});                // a renderer without them
    plain.fill(0x7000, 64, 5);
    CHECK(plain.gpu.resource_of(plain.bind(words)).format == tex::kRender8888);
}

// The colours are part of what a texture is: a palette that goes round makes each texture once, and none twice.
TEST_CASE(animated_palette) {
    TextureScene t;
    for (uint32_t n = 0; n < 64; ++n) t.put(0x8000 + n, uint8_t(n));                                    // a pixel's index is its number
    const auto palette = [&](uint32_t step) { for (uint32_t n = 0; n < 256; ++n) t.ram.write32(0x9000 + 4 * n, 0xFF000000 | step << 8 | n); };
    const StageWords words{.address = 0x8000, .number = 0x0B, .palette = 0x9000};
    std::vector<d3d::ViewId> views;
    for (uint32_t frame = 0; frame < 12; ++frame) {
        palette(frame % 4);
        const d3d::ViewId view = t.bind(words);
        if (frame < 4) views.push_back(view);
        CHECK(view == views[frame % 4]);
        CHECK(t.gpu.pixel(view, 1, 0) == (0xFF000001 | (frame % 4) << 8) && t.gpu.pixel(view, 0, 1) == (0xFF000002 | (frame % 4) << 8));
        t.cache->end_frame();
    }
    CHECK_EQ(t.gpu.uploads(), 4u);

    // The indices change under a palette that is there already
    t.put(0x8000 + 1, uint8_t(200));
    palette(1);
    CHECK(t.bind(words) == views[1] && t.gpu.pixel(views[1], 1, 0) == 0xFF0001C8);
    palette(2);
    CHECK(t.bind(words) == views[2] && t.gpu.pixel(views[2], 1, 0) == 0xFF0002C8);

    StageWords few = words;                                         // 64 colours: index 200 is colour 8
    few.palette = 0x9000 | 2u << 2;
    CHECK_EQ(t.gpu.pixel(t.bind(few), 1, 0), 0xFF000208u);
}
TEST_CASE(signed_channels) {
    TextureScene t;
    t.ram.write32(0xA000, 0x00FF7F80);
    const StageWords words{.address = 0xA000, .log_width = 0, .log_height = 0};
    StageWords red = words, all = words;
    red.filter |= kSignedRed;
    all.filter |= kSignedAll;
    CHECK_EQ(t.gpu.pixel(t.bind(words), 0), 0x00FF7F80u);
    CHECK_EQ(t.gpu.pixel(t.bind(red), 0), 0x007F7F80u);
    CHECK_EQ(t.gpu.pixel(t.bind(all), 0), 0x807FFF00u);
}
TEST_CASE(second_memory_object) {
    TextureScene t;
    t.state.texture_a = {0x10000, 0xFFFFF};
    t.state.texture_b = {0x20000, 0xFFFFF};
    t.ram.write32(0x11000, 0xFF111111);
    t.ram.write32(0x21000, 0xFF222222);
    CHECK_EQ(t.gpu.pixel(t.bind({.address = 0x1000}), 0), 0xFF111111u);
    CHECK_EQ(t.gpu.pixel(t.bind({.address = 0x1000, .second_object = true}), 0), 0xFF222222u);
}

// A program's memory is made of pages that lie anywhere in the host's.
TEST_CASE(pages_in_pieces) {
    TextureScene t;
    put_marked(t, 0x10F80, 64, 64, 1, 0, 0);                        // 16 KiB that begin 128 bytes before a page does: five pages
    for (uint32_t y = 0; y < 50; ++y) for (uint32_t x = 0; x < 100; ++x) t.ram.write32(0x20020 + y * 512 + x * 4, mark(x, y, 0, 0, 0));
    for (uint32_t n = 0; n < 256; ++n) t.ram.write32(0x2FE00 + 4 * n, 0xFF000000 | n);
    t.put(0x30800, uint8_t(255));
    t.scatter();
    CHECK(t.ram.at(0x10F80, 64 * 64 * 4) == nullptr);
    CHECK_EQ(not_marked(t, t.bind({.address = 0x10F80, .log_width = 6, .log_height = 6}), 64, 64, 1, 0, 0), 0u);
    CHECK_EQ(not_marked(t, t.bind({.address = 0x20020, .number = 0x12, .width = 100, .height = 50, .pitch = 512}), 100, 50, 1, 0, 0), 0u);
    CHECK_EQ(t.gpu.pixel(t.bind({.address = 0x30800, .number = 0x0B, .palette = 0x2FE00}), 0), 0xFF0000FFu);     // the palette lies in two pages as well
}

// Nothing to read: black in the shape that the shader reads, one line in the log, and no line for the same thing again.
TEST_CASE(what_is_no_texture) {
    TextureScene t(1u << 20);
    const uint32_t end = 1u << 20;
    const StageWords last{.address = end - 256}, over{.address = end - 252};                             // 8 x 8 texels: the last 256 bytes, and four too many
    CHECK(t.gpu.resource_of(t.bind(last)).width == 8 && t.logged.empty());
    const d3d::ViewId black = t.bind(over);
    CHECK(t.gpu.resource_of(black).width == 1 && t.gpu.pixel(black, 0) == 0xFF000000);
    CHECK(said(t, "outside of RAM"));
    CHECK(t.bind(over) == black && t.bind({.address = 0x07FFFF00}) == black);
    CHECK_EQ(t.logged.size(), size_t(1));

    const d3d::ViewId cube = t.bind({.address = end - 64, .cube = true}), box = t.bind({.address = end - 64, .log_depth = 3, .dimensions = 3});
    CHECK(t.gpu.views.at(cube.id).desc.dim == d3d::ViewDim::Cube && t.gpu.pixel(cube, 0, 0, 0, 0, 5) == 0xFF000000);
    CHECK(t.gpu.views.at(box.id).desc.dim == d3d::ViewDim::Texture3D);
    CHECK_EQ(t.logged.size(), size_t(1));                           // the format is the same

    CHECK(t.bind({.number = 0x08}) == black && said(t, "format 08"));
    CHECK(t.bind({.number = 0x12, .dimensions = 3, .width = 4, .height = 4, .pitch = 64}) == box && said(t, "in rows"));
    CHECK(t.bind({.log_width = 2, .log_height = 3, .cube = true}) == cube && said(t, "square"));
    CHECK(t.bind({.log_width = 15, .log_height = 2}) == black && said(t, "too large"));
    CHECK_EQ(t.logged.size(), size_t(5));
    CHECK_EQ(t.gpu.pixel(t.bind({.address = 0x1000, .number = 0x0B, .palette = end}), 0), 0xFF000000u);  // the indices are there and the colours are not
    CHECK(said(t, "palette"));
}
TEST_CASE(a_renderer_that_refuses) {
    TextureScene t;
    const d3d::ViewId black = t.bind({.number = 0x08});
    t.gpu.refuse = true;
    const StageWords words{.address = 0x1000};
    CHECK(t.bind(words) == black && t.bind(words) == black && said(t, "refuses"));
    CHECK(t.cache->statistics().bytes == 0);
    t.gpu.refuse = false;
    CHECK(t.bind({.address = 0x2000}) != black);
}

TEST_CASE(budget) {
    constexpr uint64_t kEach = 64 * 64 * 4;
    TextureScene t(1u << 20, {.budget = 4 * kEach});
    const auto words = [](uint32_t n) { return StageWords{.address = n * 0x4000, .log_width = 6, .log_height = 6}; };
    for (uint32_t n = 0; n < 4; ++n) t.bind(words(n));
    t.cache->end_frame();
    for (const uint32_t n : {0u, 2u, 3u}) t.bind(words(n));         // 1 was not used for the longest time
    CHECK_EQ(t.gpu.created, 4u);
    t.bind(words(4));
    CHECK(t.cache->statistics().bytes == 4 * kEach && t.cache->statistics().dropped == 1);
    for (const uint32_t n : {0u, 2u, 3u, 4u}) t.bind(words(n));
    CHECK_EQ(t.gpu.created, 5u);                                    // so it was 1 that went
    // All of this frame's are needed at once: more than the budget for so long, and never one that a draw before still has.
    t.bind(words(5));
    CHECK(t.cache->statistics().bytes == 5 * kEach && t.gpu.resources.size() == 5);
    t.cache->end_frame();
    CHECK(t.cache->statistics().bytes == 4 * kEach && t.gpu.resources.size() == 4 && t.gpu.views.size() == 4);
    t.bind(words(5));
    CHECK_EQ(t.gpu.created, 6u);
}
TEST_CASE(what_nobody_binds_goes) {
    TextureScene t(1u << 20, {.keep_frames = 3});
    const StageWords a{.address = 0x1000}, b{.address = 0x2000};
    t.bind(a);
    for (uint32_t frame = 0; frame < 3; ++frame) { t.bind(b); t.cache->end_frame(); }
    CHECK_EQ(t.cache->statistics().textures, 2u);
    t.bind(b);
    t.cache->end_frame();
    CHECK(t.cache->statistics().textures == 1 && t.gpu.resources.size() == 1);
    t.bind(b);
    CHECK_EQ(t.gpu.created, 2u);
}
TEST_CASE(targets) {
    Targets targets;
    targets.at = 0x5000;
    targets.view = d3d::ViewId{77};
    TextureScene t(1u << 20, {}, &targets);
    StageWords words{.address = 0x5000, .number = 0x12, .width = 640, .height = 480, .pitch = 2560};
    CHECK(t.bind(words) == targets.view && t.gpu.uploads() == 0);
    CHECK(targets.width == 640 && targets.height == 480 && targets.format == 0x12);
    CHECK(t.bind({.address = 0x1000}) != targets.view && targets.asked == 2 && t.gpu.uploads() == 1);
    t.bind({.address = 0x5000, .log_depth = 1, .dimensions = 3});  // no target is a volume or a cube
    t.bind({.address = 0x5000, .cube = true});
    CHECK_EQ(targets.asked, 2u);
    words.width = words.height = 4;
    words.filter |= kSignedAll;                                     // the view has the bytes as they are, and the shader needs them otherwise
    CHECK(t.bind(words) != targets.view && said(t, "signed"));
}
TEST_CASE(everything_goes_at_the_end) {
    TextureScene t;
    t.bind({.address = 0x1000});
    t.bind({.address = 0x2000, .cube = true}, 1);
    t.bind({.number = 0x08}, 2);
    t.cache.reset();
    CHECK(t.gpu.resources.empty() && t.gpu.views.empty() && t.gpu.samplers.empty());
}
// The function of interface.hpp: what the draw part calls.
TEST_CASE(the_interface) {
    TextureScene t;
    t.ram.write32(0x1000, 0x12345678);
    const std::unique_ptr<gfx::TextureCache> cache = gfx::make_texture_cache(t.gpu, t.ram, nullptr, t.ids);
    StageWords{.address = 0x1000}.put(t.state, 1);
    const gfx::TextureCache::Bound b = cache->bind(t.state, 1);
    CHECK(b.sampler && t.gpu.pixel(b.view, 0) == 0x12345678);
}

TEST_MAIN_BEGIN
    RUN(a_stage_that_is_off);
    RUN(one_texture);
    RUN(levels);
    RUN(cube);
    RUN(volume);
    RUN(rows);
    RUN(compressed);
    RUN(animated_palette);
    RUN(signed_channels);
    RUN(second_memory_object);
    RUN(pages_in_pieces);
    RUN(what_is_no_texture);
    RUN(a_renderer_that_refuses);
    RUN(budget);
    RUN(what_nobody_binds_goes);
    RUN(targets);
    RUN(everything_goes_at_the_end);
    RUN(the_interface);
TEST_MAIN_END
