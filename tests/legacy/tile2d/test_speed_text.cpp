// Four text layers (speed.hpp).
#include "speed.hpp"

namespace {

TEST_CASE(four_text_layers) {
    speed::Scene scene;
    uint32_t sum = 0;
    const double time = speed::measure("four text layers", [&](uint32_t y) {
        scene.draw_layers(y);
        sum += scene.lines[y & 3][y];
    });
    CHECK(sum != 0);
    CHECK_FASTER(time, 12);
}

}  // namespace

TEST_MAIN_BEGIN
RUN(four_text_layers);
TEST_MAIN_END
