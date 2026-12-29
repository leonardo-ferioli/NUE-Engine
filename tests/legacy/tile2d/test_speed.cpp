// What a line costs that has everything: four text layers, 128 objects, windows and blending. ctest shows no output of a test that passes, but how long it took: the time of
// this one is that of 200,000 such lines, so its seconds times five are the microseconds of a line.
#include "world.hpp"

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <new>

using namespace world;

namespace {
unsigned g_asked = 0;                                                               // how often somebody asked for memory
}
void* operator new(std::size_t size) {
    ++g_asked;
    if (void* p = std::malloc(size ? size : 1)) return p;
    std::abort();
}
void operator delete(void* p) noexcept { std::free(p); }
void operator delete(void* p, std::size_t) noexcept { std::free(p); }

namespace {

TEST_CASE(a_full_line) {
    Random random(5);
    Memory background(8), sprites(2);
    random.fill(background.bytes);
    random.fill(sprites.bytes);
    Colors colors;
    Objects objects;
    for (uint32_t n = 0; n < 128; ++n)                                              // all of them on lines 0 to 63, a dozen pixels apart
        objects.place(n, int32_t(n * 12 % 256) - 8, 0, kTall, 3, random.below(1024), n % 5 == 0 ? kBlended : 0, 0, priority(n % 4) | palette(n % 16));
    TextLayer layers[4];
    for (uint32_t i = 0; i < 4; ++i) {
        layers[i].tiles = i * 0x4000;
        layers[i].map = 0x18000 + i * 0x2000;
        layers[i].width = layers[i].height = 512;
        layers[i].x = i * 37 + 3;
        layers[i].y = i * 11;
        layers[i].colors256 = i == 3;
    }
    const ObjectRules rules = nintendo_ds_objects();                                // no limit: all 128 are drawn
    Line lines[4];
    ObjectLine object_line;
    Composition c;
    for (uint32_t i = 0; i < 4; ++i) {
        c.backgrounds[i] = &lines[i];
        c.priority[i] = uint8_t(i);
    }
    c.objects = &object_line;
    c.windows[0] = {true, 40, 200, 0, 64, 0x3F};
    c.outside_layers = 0x1F;
    c.effect = 1;
    c.first = 0x11;
    c.second = 0x2E;
    c.eva = 10;
    c.evb = 7;

    using Clock = std::chrono::steady_clock;
    constexpr uint32_t kBatches = 100, kLines = 2000;
    double fastest = 1e9;
    uint32_t sum = 0;
    const unsigned before = g_asked;
    for (uint32_t batch = 0; batch < kBatches; ++batch) {
        const Clock::time_point start = Clock::now();
        for (uint32_t i = 0; i < kLines; ++i) {
            const uint32_t y = i & 63;
            for (uint32_t n = 0; n < 4; ++n) draw_text(layers[n], background.view(), colors.plain(), {}, y, 256, lines[n]);
            draw_objects(objects.bytes.data(), sprites.view(), colors.plain(), rules, {}, y, object_line);
            uint16_t out[256];
            compose(c, y, 256, out);
            sum += out[i & 255];
        }
        fastest = std::min(fastest, std::chrono::duration<double, std::micro>(Clock::now() - start).count() / kLines);
    }
    std::printf("         %.2f microseconds for a line (%u)\n", fastest, sum);
    CHECK_EQ(g_asked, before);                                                      // no memory is asked for on the way
    uint32_t there = 0;
    for (const ObjectPixel& p : object_line) there += p.color != 0;
    CHECK(there > 200);                                                             // the objects were really drawn
#ifdef NDEBUG
    CHECK(fastest < 40.0);                                                          // far above what it takes: a busy machine is no error
#endif
}

}  // namespace

TEST_MAIN_BEGIN
RUN(a_full_line);
TEST_MAIN_END
