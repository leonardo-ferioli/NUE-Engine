// The controllers of the PlayStation 3: libraries sys_io (cellPad, cellKb, cellMouse), cellGem and cellCamera as "nothing connected".
#pragma once
#include "nue_legacy/ps3/bridge/runtime.hpp"

#include <memory>
#include <span>

namespace nue::legacy::ps3 {

struct PadState {                                                // names of what is printed on the console's controller
    bool connected = false;
    bool select = false, l3 = false, r3 = false, start = false, up = false, right = false, down = false, left = false;
    bool l1 = false, r1 = false, triangle = false, circle = false, cross = false, square = false;
    float l2 = 0, r2 = 0;                                        // 0 to 1
    float left_x = 0, left_y = 0, right_x = 0, right_y = 0;      // -1 to 1, down is positive
    float acceleration[3] = {0, 0, 1}, turn = 0;                 // in g; degrees a second around the vertical axis
};
class PadSource {
public:
    virtual ~PadSource() = default;
    virtual PadState read(uint32_t port) = 0;
    virtual void rumble(uint32_t port, bool small, uint8_t large) = 0;
};
std::unique_ptr<PadSource> make_nue_pads();

class Input {
public:
    static std::unique_ptr<Input> create(Runtime& runtime, PadSource* source);               // null: NUE's gamepads
    virtual ~Input() = default;
};
// The 24 values of CellPadData for a state, as the console packs them.
uint32_t pack_pad(const PadState& state, bool pressure, bool sensors, std::span<uint16_t, 64> button);

}  // namespace nue::legacy::ps3
