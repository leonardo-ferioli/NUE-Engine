// 128 objects (speed.hpp).
#include "speed.hpp"

namespace {

TEST_CASE(all_objects) {
    speed::Scene scene;
    uint32_t sum = 0;
    const double time = speed::measure("128 objects", [&](uint32_t y) {
        scene.draw_sprites(y);
        sum += scene.object_line[y].color;
    });
    CHECK(sum != 0);
    uint32_t there = 0;
    for (const nue::legacy::tile2d::ObjectPixel& p : scene.object_line) there += p.color != 0;
    CHECK(there > 200);                                                             // the scene is what it says
    CHECK_FASTER(time, 20);
}

}  // namespace

TEST_MAIN_BEGIN
RUN(all_objects);
TEST_MAIN_END
