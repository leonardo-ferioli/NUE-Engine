// Windows, priorities and blending (speed.hpp).
#include "speed.hpp"

namespace {

TEST_CASE(composition) {
    speed::Scene scene;
    scene.draw_layers(5);
    scene.draw_sprites(5);
    uint32_t sum = 0;
    const double time = speed::measure("composition", [&](uint32_t y) {
        scene.put_together(y);
        sum += scene.picture[y];
    });
    CHECK(sum != 0);
    CHECK_FASTER(time, 12);
}

}  // namespace

TEST_MAIN_BEGIN
RUN(composition);
TEST_MAIN_END
