// A controller of this machine as the title's.
#include "nue_test.h"
#include "support/guest.hpp"
#include "module.hpp"
#include "pad/pad_data.hpp"

using namespace nue::legacy::ps4;
using namespace nue::legacy::ps4::input;

TEST_CASE(rest) {
    PadData d;
    fill_pad(nullptr, 5, 1, 0, d);
    CHECK(!d.connected && d.left_x == 128 && d.right_y == 128 && d.buttons == 0 && d.time_us == 5 && d.connected_count == 1);
}
TEST_CASE(everything) {
    nue::legacy::platform::GamepadState s;
    s.axes[0] = -32768; s.axes[1] = 32767; s.axes[2] = 10 * 256; s.axes[4] = 32767; s.axes[5] = 100;
    s.buttons = 1u << 0 | 1u << 3 | 1u << 7;
    s.hats[0] = 1 | 8;
    PadData d;
    fill_pad(&s, 0, 1, 12, d);
    CHECK(d.connected && d.left_x == 0 && d.left_y == 255 && d.right_x == 128 && d.l2 == 255 && d.r2 == 0);
    CHECK_EQ(d.buttons, uint32_t(kCross | kTriangle | kOptions | kUp | kLeft | kL2));
}

TEST_MAIN_BEGIN
    add_input({});
    RUN(rest);
    RUN(everything);
TEST_MAIN_END
