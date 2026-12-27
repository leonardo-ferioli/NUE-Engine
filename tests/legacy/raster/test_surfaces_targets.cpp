// TargetPool with a small guest: memory of 32-bit pixels, a layer that loads a target when memory is newer and writes it back when somebody reads, as those of the consoles do.
#include "software_support.hpp"

#include "nue_legacy/raster/surfaces.hpp"

#include <algorithm>

using namespace raster_test;

namespace {

constexpr uint32_t kLayout = 1, kOther = 2;

struct Layer {
    Both device;
    TargetPool pool;
    Program plain;
    std::vector<uint32_t> memory = std::vector<uint32_t>(4096);        // from address 0
    int loads = 0, write_backs = 0;

    explicit Layer(float scale = 1) : pool(device, scale) {
        ProgramBuilder b;
        b.output(b.color0());
        plain = device.create_program(b.finish("plain"));
        pool.leaving = [this](Target& t) { write_back(t); };
    }

    void load(Target& t, Rect area) {
        ++loads;
        std::vector<uint32_t> pixels(size_t(area.width) * size_t(area.height));
        for (int32_t y = 0; y < area.height; ++y) for (int32_t x = 0; x < area.width; ++x) pixels[size_t(y * area.width + x)] = memory[(t.address + uint32_t(area.y + y) * t.stride) / 4 + uint32_t(area.x + x)];
        device.update_texture(t.color, 0, area, pixels.data(), uint32_t(area.width) * 4);
    }
    void write_back(Target& t) {
        ++write_backs;
        std::vector<uint32_t> pixels(size_t(t.width) * t.height);
        CHECK(device.read_back(t.color, {0, 0, int32_t(t.width), int32_t(t.height)}, pixels.data(), t.width * 4));
        for (uint32_t y = 0; y < t.height; ++y) for (uint32_t x = 0; x < t.width; ++x) memory[(t.address + y * t.stride) / 4 + x] = pixels[y * t.width + x];
    }
    // Fills a rectangle of a target with a grey.
    Target& fill(uint32_t address, uint32_t stride, uint32_t width, uint32_t height, Rect area, uint8_t grey) {
        Target& t = pool.at(address, stride, width, height, kLayout);
        if (t.stale) {
            pool.reading(address, stride * height, [&](Target& other) { write_back(other); });
            load(t, {0, 0, int32_t(t.width), int32_t(t.height)});
            t.stale = false;
        }
        PassDesc pass;
        pass.color = t.color;
        pass.depth = t.depth;
        pass.depth_load = pass.stencil_load = Load::clear;
        device.begin_pass(pass);
        DrawDesc d;
        d.program = plain;
        d.scissor = area;
        std::vector<Vertex> v = {at_pixel(0, 0, 1, 1), at_pixel(2, 0, 1, 1), at_pixel(0, 2, 1, 1)};
        for (Vertex& each : v) each = colored(each, grey, grey, grey, grey);
        d.vertices = v;
        device.draw(d);
        device.end_pass();
        pool.drew(t);
        return t;
    }
    uint32_t cpu_reads(uint32_t address) {
        pool.reading(address, 4, [&](Target& t) { write_back(t); });
        return memory[address / 4];
    }
    void cpu_writes(uint32_t address, uint32_t value) {
        pool.reading(address, 4, [&](Target& t) { write_back(t); });
        memory[address / 4] = value;
        pool.wrote(address, 4);
    }
};

uint32_t grey(uint32_t v) { return v * 0x01010101u; }

}  // namespace

TEST_CASE(draw_and_read_back_once) {
    Layer layer;
    // 8 x 8 pixels at address 256, rows of 64 bytes.
    Target& t = layer.fill(256, 64, 8, 8, {0, 0, 8, 8}, 7);
    CHECK(t.drawn && !t.stale);
    CHECK_EQ(layer.memory[64], 0u);
    CHECK_EQ(layer.cpu_reads(256), grey(7));
    CHECK_EQ(layer.write_backs, 1);
    CHECK(!t.drawn);
    CHECK_EQ(layer.cpu_reads(256 + 7 * 64 + 28), grey(7));
    CHECK_EQ(layer.write_backs, 1);                                    // memory has it already
    CHECK_EQ(layer.memory[64 + 8], 0u);                                // between the rows nothing was written
    // Reading somewhere else asks nobody. The last row is a whole one: its padding belongs to the target.
    layer.fill(256, 64, 8, 8, {0, 0, 8, 8}, 9);
    layer.cpu_reads(252);
    layer.cpu_reads(256 + 512);
    CHECK_EQ(layer.write_backs, 1);
    layer.cpu_reads(256 + 508);
    CHECK_EQ(layer.write_backs, 2);
    CHECK_EQ(layer.loads, 1);
}

TEST_CASE(the_cpu_writes) {
    Layer layer;
    Target& t = layer.fill(0, 32, 8, 8, {0, 0, 8, 8}, 7);
    layer.cpu_writes(4 * 9, 0x11223344);                               // the pixel (1, 1): the others are read back first
    CHECK(t.stale && !t.drawn);
    CHECK_EQ(layer.write_backs, 1);
    layer.fill(0, 32, 8, 8, {4, 0, 4, 8}, 9);                          // the right half
    CHECK_EQ(layer.loads, 2);
    CHECK_EQ(layer.cpu_reads(4 * 9), 0x11223344u);
    CHECK_EQ(layer.cpu_reads(0), grey(7));
    CHECK_EQ(layer.cpu_reads(4 * 13), grey(9));

    // A write over all of it: what was drawn is gone, and nobody reads it back.
    layer.fill(0, 32, 8, 8, {0, 0, 8, 8}, 20);
    const int before = layer.write_backs;
    std::fill(layer.memory.begin(), layer.memory.begin() + 64, 5u);
    layer.pool.wrote(0, 256);
    CHECK(t.stale && !t.drawn);
    CHECK_EQ(layer.cpu_reads(0), 5u);
    CHECK_EQ(layer.write_backs, before);
    // A write over a part of it that nobody announced: both have something newer.
    layer.fill(0, 32, 8, 8, {0, 0, 8, 8}, 21);
    layer.pool.wrote(0, 252);
    CHECK(t.stale && t.drawn);
    // Beside it, before and after.
    layer.fill(1024, 32, 8, 8, {0, 0, 8, 8}, 1);
    Target& other = layer.pool.at(1024, 32, 8, 8, kLayout);
    layer.pool.wrote(1020, 4);
    layer.pool.wrote(1024 + 256, 400);
    layer.pool.wrote(1024, 0);
    CHECK(!other.stale);
    layer.pool.wrote(1020, 5);
    CHECK(other.stale);
}

TEST_CASE(grows) {
    Layer layer;
    for (uint32_t n = 0; n < 16 * 16; ++n) layer.memory[n] = grey(100 + n / 16);
    int called = 0;
    layer.pool.grown = [&](Target& t, uint32_t old_width, uint32_t old_height) {
        ++called;
        CHECK_EQ(old_width, 8u);
        CHECK_EQ(old_height, 4u);
        layer.load(t, {int32_t(old_width), 0, int32_t(t.width - old_width), int32_t(old_height)});
        layer.load(t, {0, int32_t(old_height), int32_t(t.width), int32_t(t.height - old_height)});
    };
    Target& t = layer.fill(0, 64, 8, 4, {0, 0, 8, 4}, 7);
    const Texture small_color = t.color;
    Target& same = layer.pool.at(0, 64, 4, 2, kLayout);                // smaller: as it is
    CHECK(&same == &t);
    CHECK(t.color == small_color && t.width == 8 && t.height == 4);
    layer.pool.at(0, 64, 16, 8, kLayout);
    CHECK(!(t.color == small_color));
    CHECK(t.width == 16 && t.height == 8 && t.drawn && !t.stale);
    CHECK_EQ(called, 1);
    CHECK_EQ(layer.pool.size(), size_t(1));
    // What was drawn, and beside and below it what memory had.
    CHECK_EQ(layer.cpu_reads(0), grey(7));
    CHECK_EQ(layer.memory[3 * 16 + 7], grey(7));
    CHECK_EQ(layer.memory[3 * 16 + 8], grey(103));
    CHECK_EQ(layer.memory[4 * 16], grey(104));
    CHECK_EQ(layer.write_backs, 1);
    // One dimension after the other: the larger of both is kept.
    layer.pool.grown = {};
    layer.pool.at(0, 64, 4, 10, kLayout);
    CHECK(t.width == 16 && t.height == 10);
    std::vector<uint32_t> row(16);
    CHECK(layer.device.read_back(t.color, {0, 9, 16, 1}, row.data(), 64));
    CHECK(std::all_of(row.begin(), row.end(), [](uint32_t v) { return v == 0; }));                        // blank, when nobody loads it
}

TEST_CASE(grows_with_its_depth) {
    Layer layer;
    Target& t = layer.pool.at(0, 64, 2, 2, kLayout);
    PassDesc pass;
    pass.color = t.color;
    pass.depth = t.depth;
    pass.color_load = pass.depth_load = pass.stencil_load = Load::clear;
    pass.clear_depth = 0;
    pass.clear_stencil = 3;
    layer.device.begin_pass(pass);
    layer.device.end_pass();
    t.stale = false;
    layer.pool.at(0, 64, 3, 2, kLayout);
    uint32_t words[6] = {};
    CHECK(layer.device.read_back(t.depth, {}, words, 12));
    CHECK(words[0] == 0x03000000u && words[4] == 0x03000000u && words[2] == 0x00FFFFFFu);
}

TEST_CASE(another_layout) {
    Layer layer;
    layer.fill(0, 32, 8, 8, {0, 0, 8, 8}, 7);
    Target& other = layer.pool.at(0, 32, 8, 8, kOther);
    CHECK(other.stale && !other.drawn && other.layout == kOther);
    CHECK_EQ(layer.pool.size(), size_t(1));
    CHECK_EQ(layer.write_backs, 1);                                    // `leaving` wrote it
    CHECK_EQ(layer.memory[63], grey(7));
    layer.pool.at(0, 64, 8, 4, kOther);                                // rows of another length; not drawn, so nothing is written
    CHECK_EQ(layer.write_backs, 1);
    CHECK_EQ(layer.pool.size(), size_t(1));
}

TEST_CASE(places_in_a_target) {
    Layer layer;
    layer.pool.at(1000, 100, 25, 10, kLayout);
    uint32_t row = 0, column = 0;
    CHECK(layer.pool.containing(999) == nullptr);
    CHECK(layer.pool.containing(2000) == nullptr);
    Target* found = layer.pool.containing(1000 + 3 * 100 + 40, &row, &column);
    CHECK(found && found->address == 1000 && row == 3 && column == 40);
    CHECK(layer.pool.containing(1999) == found);
    // Two over each other: the one that was used last.
    layer.pool.at(1500, 100, 25, 10, kLayout);
    CHECK_EQ(layer.pool.containing(1600)->address, 1500u);
    CHECK_EQ(layer.pool.containing(1499)->address, 1000u);
    layer.pool.at(1000, 100, 25, 10, kLayout);
    CHECK_EQ(layer.pool.containing(1600)->address, 1000u);
    layer.pool.clear();
    CHECK(layer.pool.containing(1600) == nullptr);
}

TEST_CASE(targets_over_each_other) {
    // The lower one is drawn, then the upper one, which begins in its fourth row; whoever reads gets the newest of each.
    Layer layer;
    layer.fill(0, 32, 8, 8, {0, 0, 8, 8}, 7);
    layer.fill(96, 32, 8, 8, {0, 0, 4, 8}, 9);                         // its left half: the right one shows what the lower one had
    CHECK_EQ(layer.write_backs, 1);
    CHECK_EQ(layer.cpu_reads(96), grey(9));
    CHECK_EQ(layer.memory[24 + 4], grey(7));
    Target& lower = layer.pool.at(0, 32, 8, 8, kLayout);
    CHECK(lower.stale);                                                // the upper one changed its memory
    layer.fill(0, 32, 8, 8, {7, 7, 1, 1}, 20);
    CHECK_EQ(layer.cpu_reads(96), grey(9));
    CHECK_EQ(layer.cpu_reads(0), grey(7));
    CHECK_EQ(layer.cpu_reads(4 * 63), grey(20));

    // Drawn one after the other without a load between: written back in the order in which they were used.
    Layer second;
    std::vector<uint32_t> order;
    Target& a = second.pool.at(0, 32, 8, 8, kLayout);
    Target& b = second.pool.at(96, 32, 8, 8, kLayout);
    a.drawn = b.drawn = true;
    second.pool.at(0, 32, 8, 8, kLayout);
    second.pool.reading(0, 4096, [&](Target& t) { order.push_back(t.address); });
    CHECK(order == (std::vector<uint32_t>{96, 0}));
    CHECK(!a.drawn && !b.drawn);
}

TEST_CASE(scale_and_format) {
    const std::unique_ptr<Device> device = create_software_device();
    TargetPool pool(*device, 2);
    pool.color_format = [](uint32_t layout) { return layout == kOther ? Format::rgb5a1 : Format::rgba8; };
    Target& t = pool.at(0, 32, 8, 4, kOther);
    CHECK(t.scale == 2);
    // 16 x 8 pixels of 16 bits: the last one is there, those after it are not, and it has two bytes.
    uint8_t pixel[4] = {1, 1, 1, 1};
    CHECK(device->read_back(t.color, {15, 7, 1, 1}, pixel, 4));
    CHECK(pixel[1] != 1 && pixel[2] == 1);
    CHECK(!device->read_back(t.color, {16, 7, 1, 1}, pixel, 4));
    CHECK(!device->read_back(t.color, {15, 8, 1, 1}, pixel, 4));
    CHECK(device->read_back(t.depth, {15, 7, 1, 1}, pixel, 4));
}

TEST_CASE(nothing_is_left) {
    // Every texture that the pool made is destroyed, once.
    NullDevice device;
    {
        TargetPool pool(device);
        for (uint32_t n = 0; n < 5; ++n) pool.at(n * 4096, 64, 16, 16 + n, kLayout).stale = false;
        pool.at(0, 64, 32, 32, kLayout);
        pool.at(4096, 128, 32, 32, kLayout);
        pool.clear();
        pool.at(0, 64, 16, 16, kLayout);
    }
    CHECK(device.errors().empty());
    CHECK_EQ(device.counts().textures, 16u);                           // five pairs, one that grew, one that changed, one after clear()
}

TEST_MAIN_BEGIN
RUN(draw_and_read_back_once);
RUN(the_cpu_writes);
RUN(grows);
RUN(grows_with_its_depth);
RUN(another_layout);
RUN(places_in_a_target);
RUN(targets_over_each_other);
RUN(scale_and_format);
RUN(nothing_is_left);
TEST_MAIN_END
