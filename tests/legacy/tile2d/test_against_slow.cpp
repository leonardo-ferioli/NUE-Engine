// Random registers over random memory, always the same ones: the engine against the one of slow.hpp, which goes pixel by pixel.
#include "slow.hpp"
#include "world.hpp"

#include <algorithm>
#include <cstdio>

using namespace world;

namespace {

// Counts lines that differ and says where the first ones do.
class Lines {
public:
    explicit Lines(const char* what) : what_(what) {}
    ~Lines() {
        std::printf("         %u lines of %s, %u of 100 pixels are holes, %u lines differ\n", lines_, what_, holes_ / (lines_ * kMaxWidth / 100), wrong_);
        CHECK_EQ(wrong_, 0u);
        const uint32_t few = lines_ * kMaxWidth / 100;                               // with nearly nothing or nearly everything drawn, equal lines say little
        CHECK(holes_ > few && holes_ < lines_ * kMaxWidth - few);
    }
    Lines(const Lines&) = delete;
    Lines& operator=(const Lines&) = delete;

    // `at(x)` gives {what the engine drew, what should be there}; a hole is 0.
    template <class At> void compare(uint32_t round, At&& at) {
        ++lines_;
        bool same = true;
        for (uint32_t x = 0; x < kMaxWidth; ++x) {
            const auto [is, should_be] = at(x);
            holes_ += !should_be;
            if (is == should_be || !same) continue;
            same = false;
            if (++wrong_ <= 8) std::printf("  %s, round %u, x %u: %X and not %X\n", what_, round, x, unsigned(is), unsigned(should_be));
        }
    }

private:
    const char* what_;
    uint32_t lines_ = 0, wrong_ = 0, holes_ = 0;
};
struct Pair { uint32_t is, should_be; };

void random_colors(Random& random, Colors& colors) {
    for (uint16_t& c : colors.standard) c = uint16_t(random.next() >> 7);
    for (uint16_t& c : colors.extended) c = uint16_t(random.next() >> 7);
}
Mosaic random_mosaic(Random& random, uint32_t y) {
    Mosaic m;
    if (random.one_in(3)) return m;
    m.width = 1 + random.below(16);
    m.height = 1 + random.below(16);
    if (random.one_in(4)) m.row = int32_t(random.below(std::min(y + 1, m.height)));
    return m;
}

TEST_CASE(text_layers) {
    Random random(1);
    Memory memory(8);
    random.fill(memory.bytes);
    memory.take_page(5);
    Colors colors;
    random_colors(random, colors);
    Lines lines("text layers");
    for (uint32_t round = 0; round < 6000; ++round) {
        TextLayer l;
        l.tiles = random.below(16) * 0x2000;
        l.map = random.below(64) * 0x800;
        l.width = random.one_in(2) ? 512 : 256;
        l.height = random.one_in(2) ? 512 : 256;
        l.x = random.below(512);
        l.y = random.below(512);
        l.colors256 = random.one_in(2);
        l.mosaic = random.one_in(2);
        const uint32_t y = random.below(256), width = random.one_in(2) ? 240 : 256;
        const Mosaic mosaic = random_mosaic(random, y);
        const Palette palette = random.one_in(2) ? colors.both() : colors.plain();
        Line out;
        out.fill(0xFFFF);
        draw_text(l, memory.view(), palette, mosaic, y, width, out);
        lines.compare(round, [&](uint32_t x) { return Pair{out[x], x < width ? slow::text(l, memory.view(), palette, mosaic, x, y) : uint16_t(0)}; });
    }
}

TEST_CASE(affine_layers) {
    Random random(2);
    Memory memory(32);
    random.fill(memory.bytes);
    memory.take_page(3);
    Colors colors;
    random_colors(random, colors);
    Lines lines("turned layers");
    for (uint32_t round = 0; round < 8000; ++round) {
        AffineLayer l;
        l.surface = Surface(random.below(4));
        l.tiles = random.below(16) * 0x4000;
        l.map = random.below(64) * 0x800;
        const bool tiles = l.surface == Surface::Tiles8 || l.surface == Surface::Tiles16;
        if (tiles || random.one_in(2)) l.width = l.height = 128u << random.below(4);
        else {
            constexpr uint32_t sizes[5][2] = {{240, 160}, {160, 128}, {512, 256}, {512, 1024}, {1024, 512}};
            const uint32_t* size = sizes[random.below(5)];
            l.width = size[0];
            l.height = size[1];
        }
        const bool far = random.one_in(8);
        l.x = far ? random.between(-(1 << 27), (1 << 27) - 1) : random.between(-(40 << 8), int32_t(l.width << 8));
        l.y = far ? random.between(-(1 << 27), (1 << 27) - 1) : random.between(-(10 << 8), int32_t(l.height << 8));
        const int32_t steepest = random.one_in(8) ? 32767 : 600;
        l.dx = random.between(-steepest, steepest);
        l.dy = random.between(-steepest, steepest) / (random.one_in(2) ? 1 : 8);
        l.wrap = random.one_in(2);
        l.mosaic = random.one_in(2);
        l.alpha_bit = random.one_in(2);
        const uint32_t width = random.one_in(2) ? 240 : 256;
        const Mosaic mosaic = random_mosaic(random, 0);
        const Palette palette = random.one_in(2) ? colors.both() : colors.plain();
        Line out;
        out.fill(0xFFFF);
        draw_affine(l, memory.view(), palette, mosaic, width, out);
        lines.compare(round, [&](uint32_t x) { return Pair{out[x], x < width ? slow::affine(l, memory.view(), palette, mosaic, x) : uint16_t(0)}; });
    }
}

// Object memory of which every bit may be anything, but with enough objects on line y.
void random_objects(Random& random, Objects& objects, uint32_t y) {
    const uint32_t crowd = random.below(4);                                         // from nearly none to all
    for (uint32_t n = 0; n < 128; ++n) {
        uint32_t first = random.next() >> 8 & 0xFFFF, second = random.next() >> 8 & 0xFFFF;
        const uint32_t third = random.next() >> 8 & 0xFFFF;
        if (random.below(4) < crowd) first = (first & ~0xFFu) | ((y - random.below(80)) & 0xFF);
        if (random.one_in(3)) second = (second & ~0x1FFu) | ((random.below(64) - 32) & 0x1FF);
        objects.half(n * 8, first);
        objects.half(n * 8 + 2, second);
        objects.half(n * 8 + 4, third);
    }
    for (uint32_t n = 0; n < 32; ++n) {
        const int32_t most = random.one_in(4) ? 32767 : 500;
        objects.matrix(n, random.between(-most, most), random.between(-most, most) / 4, random.between(-most, most) / 4, random.between(-most, most));
    }
}
ObjectRules random_rules(Random& random) {
    ObjectRules r;
    switch (random.below(3)) {
        case 0:                                                                     // Game Boy Advance
            r.cycles = random.one_in(2) ? 954 : 1210;
            r.first_tile = random.one_in(4) ? 512 : 0;
            break;
        case 1:                                                                     // Nintendo DS
            r = nintendo_ds_objects();
            r.tile_unit = 32u << random.below(4);
            r.bitmap_unit = random.one_in(3) ? 0 : 128u << random.below(2);
            r.bitmap_sheet = random.one_in(2) ? 128 : 256;
            break;
        default:                                                                    // what neither has: each rule stands by itself
            r.screen_width = random.one_in(2) ? 240 : 256;
            r.cycles = random.one_in(2) ? 0 : random.below(1500);
            r.first_tile = random.one_in(3) ? random.below(1024) : 0;
            r.order_by_priority = random.one_in(2);
            r.bitmaps = random.one_in(2);
            r.strict_sheet = random.one_in(2);
            r.top_only = random.one_in(2);
            break;
    }
    r.two_dimensional = random.one_in(2);
    return r;
}
uint32_t packed(const ObjectPixel& p) { return p.color | uint32_t(p.priority) << 16 | uint32_t(p.alpha) << 19 | uint32_t(p.blended) << 24 | uint32_t(p.window) << 25; }

TEST_CASE(objects) {
    Random random(3);
    Memory memory(16);
    random.fill(memory.bytes);
    memory.take_page(7);
    Colors colors;
    random_colors(random, colors);
    Objects objects;
    ObjectLine is, should_be;
    Lines lines("objects");
    for (uint32_t round = 0; round < 6000; ++round) {
        const uint32_t y = random.below(random.one_in(4) ? 256 : 192);
        random_objects(random, objects, y);
        const ObjectRules rules = random_rules(random);
        const Mosaic mosaic = random_mosaic(random, y);
        const Palette palette = random.one_in(2) ? colors.both() : colors.plain();
        draw_objects(objects.bytes.data(), memory.view(), palette, rules, mosaic, y, is);
        slow::objects(objects.bytes.data(), memory.view(), palette, rules, mosaic, y, should_be);
        // A hole is told by its colour: what else its pixel says is compared, but for the priority, which is 4 in both.
        lines.compare(round, [&](uint32_t x) {
            return should_be[x].color || is[x].color ? Pair{packed(is[x]), packed(should_be[x])}
                                                     : Pair{uint32_t(is[x].window) << 25, uint32_t(should_be[x].window) << 25};
        });
    }
}

struct Layers {
    Line lines[4];
    ObjectLine objects;
    std::array<uint8_t, kMaxWidth> alpha;
    std::array<uint32_t, kMaxWidth> picture;
};
void random_layers(Random& random, Layers& layers) {
    for (Line& line : layers.lines)
        for (uint16_t& p : line) p = random.one_in(3) ? uint16_t(0) : uint16_t(random.next() >> 9 | kOpaque);
    for (ObjectPixel& p : layers.objects) {
        p = ObjectPixel{};
        p.window = random.one_in(3);
        if (random.one_in(2)) continue;
        p.color = uint16_t(random.next() >> 9 | kOpaque);
        p.priority = uint8_t(random.below(4));
        if (random.one_in(3)) p.blended = true;
        else if (random.one_in(2)) p.alpha = uint8_t(1 + random.below(16));
    }
    for (uint8_t& a : layers.alpha) a = uint8_t(random.one_in(4) ? 0 : random.one_in(4) ? 31 : random.below(32));
    for (uint32_t x = 0; x < kMaxWidth; ++x) layers.picture[x] = (random.next() >> 4 & 0x3F3F3F) | uint32_t(layers.alpha[x]) << 24;
}
Composition random_composition(Random& random, const Layers& layers) {
    Composition c;
    for (uint32_t i = 0; i < 4; ++i) {
        c.backgrounds[i] = random.one_in(5) ? nullptr : &layers.lines[i];
        c.priority[i] = uint8_t(random.below(4));
    }
    c.objects = random.one_in(5) ? nullptr : &layers.objects;
    c.backdrop = uint16_t(random.next() >> 9);
    const auto edge = [&](uint32_t last) { return random.one_in(4) ? 0 : random.one_in(4) ? last : random.below(256); };
    for (Window& w : c.windows) {
        w.on = random.one_in(3);
        w.left = edge(256);
        w.right = random.one_in(8) ? w.left : edge(256);
        w.top = edge(192);
        w.bottom = random.one_in(8) ? w.top : edge(192);
        w.layers = uint8_t(random.below(64));
    }
    c.object_window = random.one_in(3);
    c.object_window_layers = uint8_t(random.below(64));
    c.outside_layers = uint8_t(random.below(64));
    c.effect = uint8_t(random.below(4));
    c.first = uint8_t(random.below(256));                                           // the two highest bits are nobody's
    c.second = uint8_t(random.below(256));
    c.eva = random.below(random.one_in(4) ? 32 : 17);
    c.evb = random.below(random.one_in(4) ? 32 : 17);
    c.evy = random.below(random.one_in(4) ? 32 : 17);
    c.alpha0 = random.one_in(3) ? &layers.alpha : nullptr;
    return c;
}

TEST_CASE(composition) {
    Random random(4);
    Layers layers;
    std::array<uint16_t, kMaxWidth> narrow;
    std::array<uint32_t, kMaxWidth> wide;
    Lines narrow_lines("pictures"), wide_lines("pictures of six bits a channel");
    for (uint32_t round = 0; round < 4000; ++round) {
        if (round % 8 == 0) random_layers(random, layers);
        const Composition c = random_composition(random, layers);
        const uint32_t y = random.below(192), width = random.one_in(2) ? 240 : 256;
        const uint32_t* picture = random.one_in(2) ? layers.picture.data() : nullptr;
        const slow::Windows windows(c, y);
        narrow.fill(0);
        wide.fill(0);
        compose(c, y, width, narrow.data());
        compose_wide(c, picture, y, width, wide.data());
        narrow_lines.compare(round, [&](uint32_t x) { return Pair{narrow[x], x < width ? slow::narrow(slow::compose(c, windows, nullptr, x, false)) : uint16_t(0)}; });
        wide_lines.compare(round, [&](uint32_t x) { return Pair{wide[x], x < width ? slow::wide(slow::compose(c, windows, picture, x, true)) : 0u}; });
    }
}

}  // namespace

TEST_MAIN_BEGIN
RUN(text_layers);
RUN(affine_layers);
RUN(objects);
RUN(composition);
TEST_MAIN_END
