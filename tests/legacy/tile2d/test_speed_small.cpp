// A whole line with 128 small objects, which is what a Game Boy Advance can show at most (speed.hpp).
#include "speed.hpp"

namespace {

TEST_CASE(a_line_of_the_game_boy_advance) {
    speed::Scene scene(speed::Sprites::Small);
    uint32_t sum = 0;
    const double time = speed::measure("a line with small objects", [&](uint32_t y) {
        scene.draw_layers(y);
        scene.draw_sprites(y);
        scene.put_together(y);
        sum += scene.picture[y];
    });
    CHECK(sum != 0);
    uint32_t there = 0;
    for (const nue::legacy::tile2d::ObjectPixel& p : scene.object_line) there += p.color != 0;
    CHECK(there > 100);
    CHECK_FASTER(time, 30);
}

}  // namespace

TEST_MAIN_BEGIN
RUN(a_line_of_the_game_boy_advance);
TEST_MAIN_END
