// NUE's own list of gamepads that need help to be used as an Xbox 360 controller. A pad is found by its vendor and product id, on every platform:
//   - it is presented as an Xbox 360 pad (type, glyphs, and the button order of the DirectInput layer);
//   - its triggers count as fully pressed at `trigger_full`;
//   - `mapping` is for the systems where SDL cannot map it: without one it is a raw joystick there, and no NUE gamepad call sees it. The GUID, button and
//     axis numbers depend on the system, so a mapping holds only for the one it was measured on. A mapping of the user (SDL_GAMECONTROLLERCONFIG) or of the
//     game (nue_gamepad_add_mapping) wins over it.
#pragma once
#include <cstdint>

namespace nuei {

struct KnownPad {
    uint16_t vendor_id, product_id;
    uint8_t trigger_full;               // the trigger position that counts as fully pressed, of 255 (255: the whole travel)
    const char* mapping;                // gamecontrollerdb line for this system, or null: SDL maps the pad by itself
    // Where the HID input report carries the travel of the triggers (one byte each, 0..255), for a system where SDL sees them as buttons only.
    // 0: not used, SDL's own values are the triggers.
    uint8_t report_id, left_trigger_byte, right_trigger_byte;
};

inline constexpr KnownPad kKnownXboxPads[] = {
    // 8BitDo SN30 Pro for Android ("Xbox One SN30 Pro"): a plain HID gamepad (never XInput) that numbers its buttons in Android's order.
    // 166: 65 % of the travel is a full press; a worn trigger of this model was measured to stop at 71..95 %.
    {0x2dc8, 0x2101, 166,
#if defined(_WIN32)
     // Measured over Bluetooth: SDL sees the triggers as buttons only, so their travel is read from the HID report;
     // axis 2 repeats axis 1 and axis 5 repeats axis 4.
     "03000000c82d00000121000000000000,8BitDo SN30 Pro for Android,type:xbox360,a:b0,b:b1,x:b3,y:b4,back:b10,start:b11,guide:b12,"
     "leftshoulder:b6,rightshoulder:b7,leftstick:b13,rightstick:b14,dpup:h0.1,dpright:h0.2,dpdown:h0.4,dpleft:h0.8,"
     "leftx:a0,lefty:a1,rightx:a3,righty:a4,lefttrigger:b8,righttrigger:b9,",
     1, 13, 12},                        // HID usages Brake (left) and Accelerator (right)
#else
     // Linux (evdev names the buttons, ABS_BRAKE / ABS_GAS) and Android (key codes, AXIS_BRAKE / AXIS_GAS): SDL makes the mapping, with analogue triggers.
     nullptr, 0, 0, 0},
#endif
};

inline const KnownPad* find_known_xbox_pad(uint16_t vendor_id, uint16_t product_id) {
    for (const KnownPad& p : kKnownXboxPads) if (p.vendor_id == vendor_id && p.product_id == product_id) return &p;
    return nullptr;
}
inline bool is_known_xbox_pad(uint16_t vendor_id, uint16_t product_id) { return find_known_xbox_pad(vendor_id, product_id) != nullptr; }

// A trigger byte as a gamepad axis value: linear from 0 to `full`, which is 32767, and 32767 from there on.
constexpr int16_t trigger_axis(uint8_t v, uint8_t full) { return v >= full ? int16_t(32767) : int16_t(v * 32767 / full); }
static_assert(trigger_axis(0, 166) == 0 && trigger_axis(165, 166) < 32767 && trigger_axis(166, 166) == 32767 && trigger_axis(255, 166) == 32767);
static_assert(trigger_axis(254, 255) < 32767 && trigger_axis(255, 255) == 32767);

// The same for a trigger that SDL already gives as an axis, 0..32767.
constexpr int16_t trigger_axis_from_axis(int16_t v, uint8_t full) {
    const int32_t top = full * 32767 / 255;
    return v <= 0 ? int16_t(0) : v >= top ? int16_t(32767) : int16_t(int32_t(v) * 32767 / top);
}
static_assert(trigger_axis_from_axis(0, 166) == 0 && trigger_axis_from_axis(21330, 166) == 32767 && trigger_axis_from_axis(32767, 166) == 32767);
static_assert(trigger_axis_from_axis(10665, 166) == 16383 && trigger_axis_from_axis(12345, 255) == 12345);

}  // namespace nuei
