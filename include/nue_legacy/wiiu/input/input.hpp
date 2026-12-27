// The controllers of the Wii U: libraries vpad (the GamePad) and padscore (Wii U Pro Controller, Wii Remotes); nsyshid, nfc, ntag, nn_nfp, mic and camera as "nothing
// there". The first pad of the host, or the keyboard, is the GamePad; the others are Pro Controllers.
#pragma once
#include "nue_legacy/wiiu/bridge/runtime.hpp"

#include <memory>

namespace nue::legacy::wiiu {

struct GamePadState {
    enum : uint32_t { A = 0x8000, B = 0x4000, X = 0x2000, Y = 0x1000, Left = 0x0800, Right = 0x0400, Up = 0x0200, Down = 0x0100, ZL = 0x0080, ZR = 0x0040, L = 0x0020, R = 0x0010, Plus = 0x0008,
        Minus = 0x0004, Home = 0x0002, StickR = 0x00020000, StickL = 0x00040000 };
    bool connected = false;
    uint32_t buttons = 0;                                        // by what is printed on the console's controller: A is the right one
    float left_x = 0, left_y = 0, right_x = 0, right_y = 0;      // -1 to 1, up is positive
    bool touched = false;
    float touch_x = 0, touch_y = 0;                              // 0 to 1 across the screen
    float acceleration[3] = {0, -1, 0}, turn[3] = {};            // in g; turns a second
};
class PadSource {
public:
    virtual ~PadSource() = default;
    virtual GamePadState read(uint32_t player) = 0;              // 0: the GamePad, 1-4: channels 0-3 of padscore
    virtual void rumble(uint32_t player, bool on) = 0;
};
std::unique_ptr<PadSource> make_nue_pads();

class Input {
public:
    static std::unique_ptr<Input> create(Runtime& runtime, PadSource* source);               // null: NUE's
    virtual ~Input() = default;
};

}  // namespace nue::legacy::wiiu
