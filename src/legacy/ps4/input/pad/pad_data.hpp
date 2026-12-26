// What the title reads from a controller, in its own layout, and how a controller of this machine becomes it.
#pragma once
#include "nue_legacy/platform/input.hpp"

#include <cstdint>

namespace nue::legacy::ps4::input {

enum PadButton : uint32_t {
    kL3 = 0x2, kR3 = 0x4, kOptions = 0x8, kUp = 0x10, kRight = 0x20, kDown = 0x40, kLeft = 0x80, kL2 = 0x100, kR2 = 0x200, kL1 = 0x400, kR1 = 0x800, kTriangle = 0x1000, kCircle = 0x2000,
    kCross = 0x4000, kSquare = 0x8000, kTouchPad = 0x100000, kIntercepted = 0x80000000,
};
struct PadTouch { uint16_t x, y; uint8_t id, padding[3]; };
struct PadData {                           // OrbisPadData
    uint32_t buttons;
    uint8_t left_x, left_y, right_x, right_y;          // 0 to 255, 128 in the middle; down is 255
    uint8_t l2, r2, padding[2];
    float orientation[4], acceleration[3], angular_velocity[3];
    uint8_t touches, touch_padding[3]; uint32_t touch_reserved; PadTouch touch[2];
    uint8_t connected, connected_padding[3];
    uint64_t time_us;
    uint8_t extension[16], connected_count, count_padding[2], unique_bytes, unique[12];
};
static_assert(sizeof(PadData) == 0x78);

// `state` in the raw layout of platform::Input (axes 0-3 the sticks, 4 and 5 the triggers; buttons and hat in the order of an Xbox controller). A null state: at rest,
// not connected.
void fill_pad(const platform::GamepadState* state, uint64_t time_us, uint8_t connected_count, uint32_t dead_zone, PadData& out);

}  // namespace nue::legacy::ps4::input
