// A controller of this machine as the DualShock 4 the title expects (pad_data.hpp). By place, not by letter: the lower button is the cross.
#include "pad/pad_data.hpp"

#include <algorithm>
#include <cstdlib>
#include <iterator>

namespace nue::legacy::ps4::input {
namespace {

uint8_t stick(int16_t value, uint32_t dead_zone) {
    const int v = value / 256;             // -128 to 127
    if (std::abs(v) <= int(dead_zone)) return 128;
    return uint8_t(std::clamp(v + 128, 0, 255));
}
uint8_t trigger(int16_t value) { return uint8_t(std::clamp(value, int16_t(0), int16_t(32767)) >> 7); }

}  // namespace

void fill_pad(const platform::GamepadState* state, uint64_t time_us, uint8_t connected_count, uint32_t dead_zone, PadData& out) {
    out = PadData{};
    out.left_x = out.left_y = out.right_x = out.right_y = 128;
    out.orientation[3] = 1;                // no rotation
    out.acceleration[1] = 1;               // lying on a table: one g, upwards
    out.time_us = time_us;
    out.connected_count = connected_count;
    if (!state) return;
    out.connected = 1;
    out.left_x = stick(state->axes[0], dead_zone);
    out.left_y = stick(state->axes[1], dead_zone);
    out.right_x = stick(state->axes[2], dead_zone);
    out.right_y = stick(state->axes[3], dead_zone);
    out.l2 = trigger(state->axes[4]);
    out.r2 = trigger(state->axes[5]);
    // raw buttons of an Xbox controller: A B X Y, bumpers, back, start, the sticks. Back is the click of the touch pad, the button titles give the map to.
    static constexpr uint32_t kButtons[] = {kCross, kCircle, kSquare, kTriangle, kL1, kR1, kTouchPad, kOptions, kL3, kR3};
    for (unsigned i = 0; i < std::size(kButtons); ++i) if (state->buttons >> i & 1) out.buttons |= kButtons[i];
    if (state->hats[0] & 1) out.buttons |= kUp;
    if (state->hats[0] & 2) out.buttons |= kRight;
    if (state->hats[0] & 4) out.buttons |= kDown;
    if (state->hats[0] & 8) out.buttons |= kLeft;
    if (out.l2 > 25) out.buttons |= kL2;
    if (out.r2 > 25) out.buttons |= kR2;
}

}  // namespace nue::legacy::ps4::input
