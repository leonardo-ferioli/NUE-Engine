// What a line costs that has everything: four text layers, 128 objects all of which meet it, windows and blending. Half of all pixels are holes, at random: titles are kinder.
// ctest shows no output of a test that passes, but how long it took: each test_speed_* does its part for 200,000 lines, so its seconds times five are the microseconds of a line.
#pragma once
#include "world.hpp"

#include <algorithm>
#include <chrono>
#include <cstdio>

namespace speed {
using namespace world;

// Large: 128 objects of 32 pixels and no limit of time, 4,096 pixels a line. Small: 128 of 8 pixels, about as much as a Game Boy Advance has time for.
enum class Sprites { Large, Small };

struct Scene {
    explicit Scene(Sprites size = Sprites::Large) : background(8), sprites(2), rules(size == Sprites::Large ? nintendo_ds_objects() : ObjectRules{}) {
        Random random(5);
        random.fill(background.bytes);
        random.fill(sprites.bytes);
        for (uint32_t n = 0; n < 128; ++n)                                          // all of them on lines 0 to 31
            objects.place(n, int32_t(n * 12 % 256) - 8, 0, kTall, size == Sprites::Large ? 3 : 1, random.below(1024), n % 5 == 0 ? kBlended : 0, 0,
                          priority(n % 4) | palette(n % 16));
        for (uint32_t i = 0; i < 4; ++i) {
            layers[i].tiles = i * 0x4000;
            layers[i].map = 0x18000 + i * 0x2000;
            layers[i].width = layers[i].height = 512;
            layers[i].x = i * 37 + 3;
            layers[i].y = i * 11;
            layers[i].colors256 = i == 3;
            composition.backgrounds[i] = &lines[i];
            composition.priority[i] = uint8_t(i);
        }
        composition.objects = &object_line;
        composition.windows[0] = {true, 40, 200, 0, 64, 0x3F};
        composition.outside_layers = 0x1F;
        composition.effect = 1;
        composition.first = 0x11;
        composition.second = 0x2E;
        composition.eva = 10;
        composition.evb = 7;
    }
    Scene(const Scene&) = delete;
    Scene& operator=(const Scene&) = delete;

    void draw_layers(uint32_t y) {
        for (uint32_t i = 0; i < 4; ++i) draw_text(layers[i], background.view(), colors.plain(), {}, y, 256, lines[i]);
    }
    void draw_sprites(uint32_t y) { draw_objects(objects.bytes.data(), sprites.view(), colors.plain(), rules, {}, y, object_line); }
    void put_together(uint32_t y) { compose(composition, y, 256, picture); }

    Memory background, sprites;
    Colors colors;
    Objects objects;
    ObjectRules rules;
    TextLayer layers[4];
    Line lines[4]{};
    ObjectLine object_line;
    Composition composition;
    uint16_t picture[256]{};
};

// `one(y)` does a line. Microseconds for one, from the fastest of a hundred parts: others use the machine as well.
template <class One> double measure(const char* what, One&& one) {
    using Clock = std::chrono::steady_clock;
    constexpr uint32_t kParts = 100, kLines = 2000;
    double fastest = 1e9;
    for (uint32_t part = 0; part < kParts; ++part) {
        const Clock::time_point start = Clock::now();
        for (uint32_t i = 0; i < kLines; ++i) one(i & 31);
        fastest = std::min(fastest, std::chrono::duration<double, std::micro>(Clock::now() - start).count() / kLines);
    }
    std::printf("         %s: %.2f microseconds a line\n", what, fastest);
    return fastest;
}
// The limits lie far above what it takes: a busy machine is no error, and a build without optimisation is not measured.
#ifdef NDEBUG
#define CHECK_FASTER(microseconds, limit) CHECK((microseconds) < (limit))
#else
#define CHECK_FASTER(microseconds, limit) CHECK((microseconds) > 0)
#endif

}  // namespace speed
