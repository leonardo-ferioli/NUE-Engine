// Windows, priorities and effects: every number worked out by hand.
#include "world.hpp"

using namespace world;

namespace {

constexpr uint16_t rgb(uint32_t red, uint32_t green, uint32_t blue) { return uint16_t(red | green << 5 | blue << 10); }
constexpr uint16_t kWhite = 0x7FFF, kBlack = 0, kGrey = 0x4210;
constexpr uint8_t kBg0 = 1, kBg1 = 2, kBg2 = 4, kBg3 = 8, kObj = 16, kFx = 32, kBack = 32;           // bits of windows and targets; the sixth is effects or backdrop

Line full(uint32_t color) {
    Line line;
    line.fill(uint16_t(color | kOpaque));
    return line;
}
ObjectLine objects_of(uint32_t color, uint8_t priority) {
    ObjectPixel pixel;
    pixel.color = uint16_t(color | kOpaque);
    pixel.priority = priority;
    ObjectLine line;
    line.fill(pixel);
    return line;
}
using Picture = std::array<uint16_t, kMaxWidth>;
Picture picture(const Composition& c, uint32_t y = 0, uint32_t width = 256) {
    Picture out;
    out.fill(0xEEEE);
    compose(c, y, width, out.data());
    return out;
}
uint16_t first_pixel(const Composition& c, uint32_t y = 0) { return picture(c, y)[0]; }

TEST_CASE(who_is_uppermost) {
    const Line a = full(1), b = full(2), d = full(4);
    Line c = full(3);
    Composition k;
    k.backdrop = 9;
    CHECK_EQ(first_pixel(k), 9);                                                    // all off: the backdrop
    k.backgrounds = {&a, &b, &c, &d};
    k.priority = {1, 0, 3, 2};
    CHECK_EQ(first_pixel(k), 2);
    k.priority = {1, 1, 1, 1};
    CHECK_EQ(first_pixel(k), 1);                                                    // the same priority: the lowest number
    k.priority = {3, 3, 2, 2};
    CHECK_EQ(first_pixel(k), 3);
    c[0] = 0;                                                                       // a hole shows what lies under it
    CHECK_EQ(picture(k)[0], 4);
    CHECK_EQ(picture(k)[1], 3);
    k.backgrounds = {nullptr, nullptr, &c, nullptr};
    CHECK_EQ(picture(k)[0], 9);
    k.backdrop = 0x8009;                                                            // bit 15 is none of a picture's
    CHECK_EQ(picture(k)[0], 9);

    const ObjectLine objects = objects_of(5, 2);
    k.objects = &objects;
    k.backgrounds = {&a, &b, nullptr, &d};
    k.priority = {2, 2, 0, 1};
    CHECK_EQ(first_pixel(k), 4);
    k.priority = {2, 2, 0, 2};
    CHECK_EQ(first_pixel(k), 5);                                                    // objects before backgrounds of the same priority
    k.priority = {1, 2, 0, 2};
    CHECK_EQ(first_pixel(k), 1);
    const Picture narrow = picture(k, 0, 240);
    CHECK_EQ(narrow[239], 1);
    CHECK_EQ(narrow[240], 0xEEEE);
}

TEST_CASE(windows) {
    const Line a = full(1), b = full(2), d = full(3);
    Composition k;
    k.backgrounds = {&a, &b, &d, nullptr};
    k.windows[0] = {true, 10, 20, 5, 9, kBg1};
    k.windows[1] = {true, 15, 30, 0, 160, kBg2};
    k.outside_layers = kBg0;
    Picture p = picture(k, 5);
    CHECK_EQ(p[9], 1);
    CHECK_EQ(p[10], 2);
    CHECK_EQ(p[19], 2);                                                             // window 0 goes before window 1
    CHECK_EQ(p[20], 3);
    CHECK_EQ(p[29], 3);
    CHECK_EQ(p[30], 1);
    CHECK_EQ(picture(k, 4)[10], 1);
    CHECK_EQ(picture(k, 4)[15], 3);
    CHECK_EQ(picture(k, 8)[10], 2);
    CHECK_EQ(picture(k, 9)[10], 1);
    k.windows[0].layers = 0;                                                        // nothing of all may show: the backdrop
    k.backdrop = 7;
    CHECK_EQ(picture(k, 5)[10], 7);
    k.windows[0].on = k.windows[1].on = false;                                      // without any window, `outside` says nothing
    k.outside_layers = 0;
    CHECK_EQ(first_pixel(k), 1);
}

TEST_CASE(windows_at_the_edges) {
    const Line a = full(1);
    Composition k;
    k.backgrounds[0] = &a;
    k.backdrop = 7;
    k.outside_layers = 0;
    const auto shown = [&](uint32_t left, uint32_t right, uint32_t top, uint32_t bottom, uint32_t y) {
        k.windows[0] = {true, left, right, top, bottom, 0x3F};
        const Picture p = picture(k, y);
        std::string s;                                                              // where it begins and ends
        for (uint32_t x = 0; x < 256; ++x)
            if (x == 0 || p[x] != p[x - 1]) s += (s.empty() ? "" : " ") + std::to_string(x) + (p[x] == 1 ? "+" : "-");
        return s;
    };
    CHECK(shown(200, 256, 0, 160, 0) == "0- 200+");                                 // up to the last pixel
    CHECK(shown(200, 255, 0, 160, 0) == "0- 200+ 255-");
    CHECK(shown(0, 256, 0, 160, 0) == "0+");
    CHECK(shown(250, 5, 0, 160, 0) == "0+ 5- 250+");                                // round the edge
    CHECK(shown(250, 0, 0, 160, 0) == "0- 250+");
    CHECK(shown(1, 0, 0, 160, 0) == "0- 1+");
    CHECK(shown(0, 0, 0, 160, 0) == "0-");                                          // the same edges: never open
    CHECK(shown(77, 77, 0, 160, 0) == "0-");
    CHECK(shown(0, 256, 150, 3, 0) == "0+");                                        // and the same from above to below
    CHECK(shown(0, 256, 150, 3, 2) == "0+");
    CHECK(shown(0, 256, 150, 3, 3) == "0-");
    CHECK(shown(0, 256, 150, 3, 149) == "0-");
    CHECK(shown(0, 256, 150, 3, 150) == "0+");
    CHECK(shown(0, 256, 40, 40, 40) == "0-");
}

TEST_CASE(the_window_of_the_objects) {
    const Line a = full(1), b = full(2), d = full(3);
    ObjectLine objects = objects_of(5, 0);
    objects[8].window = objects[9].window = objects[12].window = true;
    Composition k;
    k.backgrounds = {&a, &b, &d, nullptr};
    k.objects = &objects;
    k.object_window = true;
    k.object_window_layers = kBg1;
    k.outside_layers = kBg0;
    k.windows[1] = {true, 9, 12, 0, 160, kObj};
    const Picture p = picture(k);
    CHECK_EQ(p[7], 1);
    CHECK_EQ(p[8], 2);
    CHECK_EQ(p[9], 5);                                                              // the other windows go before it
    CHECK_EQ(p[11], 5);
    CHECK_EQ(p[12], 2);
    CHECK_EQ(p[13], 1);
    k.object_window = false;
    CHECK_EQ(picture(k)[8], 1);
}

TEST_CASE(blending) {
    Line a = full(kWhite);
    const Line b = full(kBlack);
    Composition k;
    k.backgrounds[0] = &a;
    k.backgrounds[1] = &b;
    k.effect = 1;
    k.first = kBg0;
    k.second = kBg1;
    k.eva = k.evb = 8;
    CHECK_EQ(first_pixel(k), rgb(16, 15, 16));                                      // 31 x 8 + 8 = 256; green has six bits: 62 x 8 + 8 = 504, 31 of 63
    k.eva = 16;
    k.evb = 0;
    CHECK_EQ(first_pixel(k), kWhite);
    k.eva = 0;
    k.evb = 16;
    CHECK_EQ(first_pixel(k), kBlack);
    k.eva = k.evb = 16;                                                             // more than there is
    a = full(rgb(20, 20, 3));
    const Line half = full(rgb(15, 12, 28));
    k.backgrounds[1] = &half;
    CHECK_EQ(first_pixel(k), rgb(31, 31, 31));
    a = full(rgb(3, 4, 5));
    const Line little = full(rgb(6, 7, 8));
    k.backgrounds[1] = &little;
    CHECK_EQ(first_pixel(k), rgb(9, 11, 13));
    k.eva = k.evb = 31;                                                             // five bits in the register, 16 at most
    CHECK_EQ(first_pixel(k), rgb(9, 11, 13));
    k.eva = 3;
    k.evb = 5;                                                                      // 3 x 3 + 6 x 5 + 8 = 47; 8 x 3 + 14 x 5 + 8 = 102; 5 x 3 + 8 x 5 + 8 = 63
    CHECK_EQ(first_pixel(k), rgb(2, 3, 3));
}

TEST_CASE(what_blending_needs) {
    const Line a = full(rgb(10, 0, 0)), b = full(rgb(0, 10, 0)), d = full(rgb(0, 0, 10));
    Composition k;
    k.backgrounds = {&a, &b, &d, nullptr};
    k.effect = 1;
    k.eva = k.evb = 16;
    k.first = kBg0;
    k.second = kBg2;
    CHECK_EQ(first_pixel(k), rgb(10, 0, 0));                                        // background 1 lies between the two
    k.backgrounds[1] = nullptr;
    CHECK_EQ(first_pixel(k), rgb(10, 0, 10));
    k.first = kBg3;
    CHECK_EQ(first_pixel(k), rgb(10, 0, 0));
    k.first = kBg0;
    k.effect = 0;
    CHECK_EQ(first_pixel(k), rgb(10, 0, 0));
    k.effect = 1;
    k.windows[0] = {true, 0, 5, 0, 160, uint8_t(0x3F & ~kFx)};                      // no effects inside
    CHECK_EQ(picture(k)[4], rgb(10, 0, 0));
    CHECK_EQ(picture(k)[5], rgb(10, 0, 10));
    k.windows[0].layers = uint8_t(0x3F & ~kBg2);                                    // the second target is not shown there: what is under it is the backdrop
    CHECK_EQ(picture(k)[4], rgb(10, 0, 0));
    k.windows[0].on = false;
    k.backgrounds[2] = nullptr;
    k.backdrop = rgb(1, 2, 3);
    k.second = kBack;
    CHECK_EQ(first_pixel(k), rgb(11, 2, 3));
    k.backgrounds[0] = nullptr;                                                     // the backdrop with itself: nothing lies under it
    k.first = kBack;
    CHECK_EQ(first_pixel(k), rgb(1, 2, 3));
    k.effect = 2;
    k.evy = 16;
    CHECK_EQ(first_pixel(k), kWhite);                                               // but it can be made brighter
}

TEST_CASE(brightness) {
    const Line a = full(rgb(0, 31, 10));
    Composition k;
    k.backgrounds[0] = &a;
    k.first = kBg0;
    k.effect = 2;
    k.evy = 16;
    CHECK_EQ(first_pixel(k), kWhite);
    k.evy = 31;
    CHECK_EQ(first_pixel(k), kWhite);
    k.evy = 0;
    CHECK_EQ(first_pixel(k), rgb(0, 31, 10));
    k.evy = 8;                                                                      // 0 + (31 x 8 + 8) / 16; 62 + (1 x 8 + 8) / 16 = 63; 10 + (21 x 8 + 8) / 16
    CHECK_EQ(first_pixel(k), rgb(16, 31, 21));
    k.effect = 3;                                                                   // 0; 62 - (62 x 8 + 7) / 16 = 31; 10 - (80 + 7) / 16 = 5
    CHECK_EQ(first_pixel(k), rgb(0, 15, 5));
    k.evy = 16;
    CHECK_EQ(first_pixel(k), kBlack);
    k.first = kBg1;
    CHECK_EQ(first_pixel(k), rgb(0, 31, 10));
    const Line black = full(kBlack);
    k.backgrounds[0] = &black;
    k.first = kBg0;
    k.effect = 2;
    k.evy = 8;
    CHECK_EQ(first_pixel(k), kGrey);
}

TEST_CASE(objects_that_blend) {
    const Line b = full(rgb(0, 0, 8));
    ObjectLine objects = objects_of(rgb(16, 0, 0), 0);
    for (ObjectPixel& o : objects) o.blended = true;
    Composition k;
    k.backgrounds[1] = &b;
    k.objects = &objects;
    k.second = kBg1;
    k.eva = 8;
    k.evb = 16;
    CHECK_EQ(first_pixel(k), rgb(8, 0, 8));                                         // they need no effect and are first targets by themselves
    k.first = kObj;
    k.effect = 3;
    k.evy = 16;
    CHECK_EQ(first_pixel(k), rgb(8, 0, 8));                                         // blending goes before brightness
    k.second = 0;
    CHECK_EQ(first_pixel(k), kBlack);                                               // but only with a second target; without one they are like others
    k.second = kBg1;
    k.effect = 0;
    k.windows[0] = {true, 0, 256, 0, 160, uint8_t(0x3F & ~kFx)};
    CHECK_EQ(first_pixel(k), rgb(8, 0, 8));                                         // and a window that forbids effects does not hold them
    k.windows[0].on = false;
    for (ObjectPixel& o : objects) o.blended = false, o.alpha = 4;                  // a bitmap object brings its own numbers: 16 x 4, 8 x 12
    CHECK_EQ(first_pixel(k), rgb(4, 0, 6));
    for (ObjectPixel& o : objects) o.alpha = 16;
    CHECK_EQ(first_pixel(k), rgb(16, 0, 0));
}

TEST_CASE(the_three_dimensional_layer) {
    const Line picture0 = full(rgb(31, 0, 0)), b = full(rgb(0, 31, 0));
    std::array<uint8_t, kMaxWidth> alpha{};
    alpha[0] = 31;
    alpha[1] = 15;
    alpha[2] = 0;
    alpha[3] = 1;
    Composition k;
    k.backgrounds = {&picture0, &b, nullptr, nullptr};
    k.alpha0 = &alpha;
    k.second = kBg1;
    Picture p = picture(k);
    CHECK_EQ(p[0], rgb(31, 0, 0));
    CHECK_EQ(p[1], rgb(16, 15, 0));                                                 // (31 x 16 + 16) / 32; (62 x 16 + 16) / 32 = 31 of 63
    CHECK_EQ(p[2], rgb(0, 31, 0));                                                  // nothing of the 3D picture there
    CHECK_EQ(p[3], rgb(2, 29, 0));                                                  // (31 x 2 + 16) / 32; (62 x 30 + 16) / 32 = 58 of 63
    k.second = 0;                                                                   // without a second target under it, it covers
    p = picture(k);
    CHECK_EQ(p[1], rgb(31, 0, 0));
    CHECK_EQ(p[2], rgb(0, 31, 0));
    k.first = kBg0;                                                                 // and is a background like others
    k.effect = 3;
    k.evy = 16;
    CHECK_EQ(picture(k)[1], kBlack);
    k.priority = {1, 0, 0, 0};                                                      // under another layer it is a second target like others
    k.first = kBg1;
    k.second = kBg0;
    k.effect = 1;
    k.eva = k.evb = 16;
    p = picture(k);
    CHECK_EQ(p[1], rgb(31, 31, 0));
    CHECK_EQ(p[2], rgb(0, 31, 0));
}

TEST_CASE(six_bits_a_channel) {
    const Line a = full(kWhite), b = full(kBlack);
    Composition k;
    k.backgrounds = {&a, &b, nullptr, nullptr};
    std::array<uint32_t, kMaxWidth> out;
    out.fill(0xEEEEEEEE);
    const auto wide = [&](const uint32_t* line = nullptr) {
        compose_wide(k, line, 0, 250, out.data());
        return out[0];
    };
    CHECK_EQ(wide(), 0x3E3E3Eu);                                                    // white of a palette is 62 of 63
    CHECK_EQ(out[249], 0x3E3E3Eu);
    CHECK_EQ(out[250], 0xEEEEEEEEu);
    k.effect = 1;
    k.first = kBg0;
    k.second = kBg1;
    k.eva = k.evb = 8;
    CHECK_EQ(wide(), 0x1F1F1Fu);                                                    // (62 x 8 + 8) / 16
    k.effect = 2;
    k.evy = 16;
    CHECK_EQ(wide(), 0x3F3F3Fu);
    k.effect = 0;

    const Line c = full(rgb(0, 10, 31));
    k.backgrounds[1] = &c;
    std::array<uint32_t, kMaxWidth> line{};
    line[0] = 0x1F010203;                                                           // red 3, green 2, blue 1; alpha 31
    line[1] = 0x0F010203;
    line[2] = 0x003F3F3F;
    k.second = kBg1;
    CHECK_EQ(wide(line.data()), 0x010203u);                                         // it takes the place of background 0 and keeps its bits
    CHECK_EQ(out[1], 0x200B02u);                                                    // (3 x 16 + 16) / 32; (2 x 16 + 20 x 16 + 16) / 32; (1 x 16 + 62 x 16 + 16) / 32 = 32
    CHECK_EQ(out[2], 0x3E1400u);
    k.backgrounds[0] = nullptr;                                                     // also where the composition has none
    CHECK_EQ(wide(line.data()), 0x010203u);
    k.outside_layers = 0x3E;
    k.windows[0] = {true, 5, 6, 0, 160, 0x3F};                                      // windows hide it like others
    CHECK_EQ(wide(line.data()), 0x3E1400u);
}

}  // namespace

TEST_MAIN_BEGIN
RUN(who_is_uppermost);
RUN(windows);
RUN(windows_at_the_edges);
RUN(the_window_of_the_objects);
RUN(blending);
RUN(what_blending_needs);
RUN(brightness);
RUN(objects_that_blend);
RUN(the_three_dimensional_layer);
RUN(six_bits_a_channel);
TEST_MAIN_END
