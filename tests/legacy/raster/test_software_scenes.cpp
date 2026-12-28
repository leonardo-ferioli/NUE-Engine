// Whole pictures (software_scenes.hpp): the null device takes every call that makes them and hashes them the same each time, places that can be worked out by hand have their colour, and the CPU device draws
// the same bits on every host. The five hashes at the end were not taken from the device: software_scenes.py draws the pictures another way, by the rules in the module's README, and prints them.
#include "software_scenes.hpp"
#include "software_support.hpp"

#include <algorithm>

using namespace raster_test;

static Rgba at(const std::vector<uint8_t>& pixels, uint32_t x, uint32_t y) {
    const uint8_t* p = pixels.data() + (size_t(y) * kSceneSize + x) * 4;
    return {p[0], p[1], p[2], p[3]};
}

TEST_CASE(any_device_takes_the_calls) {
    for (const Scene& scene : all_scenes()) {
        Both device;
        CHECK_EQ(scene.draw(device).size(), size_t(kSceneSize) * kSceneSize * 4);
        NullDevice one(true), two(true), without(false);
        CHECK(!scene.draw(one).empty());
        scene.draw(two);
        CHECK(one.hash() == two.hash());
        CHECK(one.hash() == device.null().hash());
        CHECK(one.errors().empty());
        scene.draw(without);                                   // a device that cannot read the target
        CHECK(without.errors().empty());
    }
    for (const SceneProgram& each : scene_programs()) {
        CHECK(each.program.check().empty());
        CHECK_EQ(int(each.program.samplers()), int(each.textures));
        CHECK_EQ(each.program.reads_target(), each.reads_target);
    }
}

TEST_CASE(shapes_by_hand) {
    const std::unique_ptr<Device> device = create_software_device();
    const std::vector<uint8_t> pixels = scenes::shapes(*device);
    CHECK(at(pixels, 0, 0) == (Rgba{26, 51, 77, 255}));                    // the background: 25.5, 51, 76.5
    CHECK(at(pixels, 5, 5) == (Rgba{255, 0, 255, 255}));                   // the points
    CHECK(at(pixels, 58, 6) == (Rgba{0, 255, 255, 255}));
    CHECK(at(pixels, 2, 60) == (Rgba{255, 255, 255, 255}));                // the white line: its first pixel, its last one, and the end that is not drawn
    CHECK(at(pixels, 29, 60) == (Rgba{255, 255, 255, 255}));
    CHECK(!(at(pixels, 30, 60) == (Rgba{255, 255, 255, 255})));
    CHECK(close(at(pixels, 33, 15), {128, 128, 0, 255}, 1));               // half way down the other
}

TEST_CASE(indexed_by_hand) {
    const std::unique_ptr<Device> device = create_software_device();
    const std::vector<uint8_t> pixels = scenes::indexed(*device);
    int wrong = 0;
    for (uint32_t y = 0; y < 60; ++y) {
        for (uint32_t x = 0; x < 64; ++x) {
            const uint32_t n = (x / 5 + y / 3) & 15;
            // The palette is row 63 of the memory: red n * 2, green 31 - n, blue n * 7 without its upper bits, alpha the lowest bit of n.
            const int r = int(std::lround(double(n * 2) * 255 / 31)), g = int(std::lround(double(31 - n) * 255 / 31)), b = int(std::lround(double(n * 7 & 31) * 255 / 31));
            wrong += !(at(pixels, x, y) == Rgba{r, g, b, int(n & 1) * 255});
        }
    }
    CHECK_EQ(wrong, 0);
    CHECK(at(pixels, 10, 62) == (Rgba{0, 0, 0, 255}));
}

TEST_CASE(curves_by_hand) {
    const std::unique_ptr<Device> device = create_software_device();
    const std::vector<uint8_t> pixels = scenes::curves(*device);
    int wrong = 0;
    for (uint32_t row = 0; row < kSceneSize; row += 7) {
        for (uint32_t column = 0; column < kSceneSize; column += 5) {
            const double x = (column + 0.5) / 32, y = (row + 0.5) / 32;
            const double means[4] = {std::pow(2, x - 2), std::log(y + 1) / std::log(2.0) / 2, std::sqrt(x * x + y * y) * 0.33, 0.2 * x + 0.3 * y};
            const Rgba got = at(pixels, column, row);
            const int channels[4] = {got.r, got.g, got.b, got.a};
            for (int n = 0; n < 4; ++n) wrong += std::fabs(channels[n] - std::min(means[n], 1.0) * 255) > 0.51;
        }
    }
    CHECK_EQ(wrong, 0);
}

TEST_CASE(multiplied_by_hand) {
    // Outside of the first triangle and in the first rectangle, near its lower right corner: 2 * 150 / 255 * (102, 153, 204) and less than the whole.
    const std::unique_ptr<Device> device = create_software_device();
    const std::vector<uint8_t> pixels = scenes::multiplied(*device);
    CHECK(at(pixels, 60, 60) == (Rgba{102, 153, 204, 255}));
    CHECK(close(at(pixels, 55, 49), {120, 179, 238, 255}, 3));             // 120, 180, 240 at the corner itself, one time and not two
}

TEST_CASE(the_same_bits_on_every_host) {
    const uint64_t expected[5] = {0xADC642BCCC75EC81, 0xCC26D0B6836F447A, 0xA3DD258C40BBB2CD, 0xF7E9ED245C1DDDE1, 0x143E9444B0772209};         // of software_scenes.py
    for (size_t n = 0; n < 5; ++n) {
        const Scene& scene = all_scenes()[n];
        const std::unique_ptr<Device> one = create_software_device(), two = create_software_device();
        const uint64_t hash = picture_hash(scene.draw(*one));
        CHECK(hash == picture_hash(scene.draw(*two)));
        CHECK(hash == expected[n]);
        if (hash != expected[n]) std::printf("  %s: 0x%016llX\n", scene.name, static_cast<unsigned long long>(hash));
    }
}

TEST_MAIN_BEGIN
RUN(any_device_takes_the_calls);
RUN(shapes_by_hand);
RUN(indexed_by_hand);
RUN(curves_by_hand);
RUN(multiplied_by_hand);
RUN(the_same_bits_on_every_host);
TEST_MAIN_END
