// NUE's own list of gamepads that SDL's database does not know: without an entry the device is a raw joystick, and no NUE gamepad call sees it.
// To add one: a line per device below, with the GUID, button, axis and hat numbers SDL reports for it (they depend on the system, so a line only holds
// for the system it was measured on). A mapping of the user (SDL_GAMECONTROLLERCONFIG) or of the game (nue_gamepad_add_mapping) wins over this list.
#pragma once
#include <cstdint>

namespace nuei {

struct KnownPad {
    uint16_t vendor_id, product_id;
    const char* mapping;                // gamecontrollerdb line; type: decides what the pad is presented as
    // Where the HID input report carries the travel of the triggers (one byte each, 0..255), for a pad whose triggers SDL sees as buttons only.
    // 0: not used, the mapping alone drives the triggers.
    uint8_t report_id, left_trigger_byte, right_trigger_byte;
    uint8_t trigger_full;               // the byte value that counts as fully pressed (255: the whole travel)
};

// Pads presented as an Xbox 360 controller.
inline constexpr KnownPad kKnownXboxPads[] = {
#if defined(_WIN32)
    // 8BitDo SN30 Pro for Android over Bluetooth: a plain HID gamepad (never XInput) that numbers its buttons in Android's order.
    // Measured on the device: SDL sees the triggers as buttons only, so their travel is read from the HID report;
    // axis 2 repeats axis 1 and axis 5 repeats axis 4.
    {0x2dc8, 0x2101,
     "03000000c82d00000121000000000000,8BitDo SN30 Pro for Android,type:xbox360,a:b0,b:b1,x:b3,y:b4,back:b10,start:b11,guide:b12,"
     "leftshoulder:b6,rightshoulder:b7,leftstick:b13,rightstick:b14,dpup:h0.1,dpright:h0.2,dpdown:h0.4,dpleft:h0.8,"
     "leftx:a0,lefty:a1,rightx:a3,righty:a4,lefttrigger:b8,righttrigger:b9,",
     1, 13, 12,                         // HID usages Brake (left) and Accelerator (right)
     166},                              // 65 % of the travel is a full press: a worn trigger of this model was measured to stop at 71..95 %
#endif
    {0, 0, nullptr, 0, 0, 0, 255}                     // end (an array cannot be empty)
};

inline const KnownPad* find_known_xbox_pad(uint16_t vendor_id, uint16_t product_id) {
    for (const KnownPad& p : kKnownXboxPads) if (p.mapping && p.vendor_id == vendor_id && p.product_id == product_id) return &p;
    return nullptr;
}
inline bool is_known_xbox_pad(uint16_t vendor_id, uint16_t product_id) { return find_known_xbox_pad(vendor_id, product_id) != nullptr; }

// A trigger byte as a gamepad axis value: linear from 0 to `full`, which is 32767, and 32767 from there on.
constexpr int16_t trigger_axis(uint8_t v, uint8_t full) { return v >= full ? int16_t(32767) : int16_t(v * 32767 / full); }
static_assert(trigger_axis(0, 166) == 0 && trigger_axis(165, 166) < 32767 && trigger_axis(166, 166) == 32767 && trigger_axis(255, 166) == 32767);
static_assert(trigger_axis(254, 255) < 32767 && trigger_axis(255, 255) == 32767);

}  // namespace nuei
