// The Wii's controllers. The game holds a Bluetooth stack of its own and talks to a USB module behind IOS (/dev/usb/oh1/57e/305): the layer is that module, with
// remotes in reach of it. The four GameCube ports are there as well.
#pragma once
#include "nue_legacy/dol/input/serial.hpp"
#include "nue_legacy/wii/bridge/guest.hpp"

#include <array>
#include <memory>
#include <span>

namespace nue::legacy::wii {

enum class Extension : uint32_t { None, Nunchuk, Classic, ClassicPro };
struct RemoteState {
    enum : uint16_t { Left = 1, Right = 2, Down = 4, Up = 8, Plus = 0x10, Two = 0x100, One = 0x200, B = 0x400, A = 0x800, Minus = 0x1000, Z = 0x2000, C = 0x4000, Home = 0x8000 };
    bool connected = false;
    uint16_t buttons = 0;
    std::array<float, 3> acceleration{0, 0, 1};                  // in g, of the remote; at rest on a table z is 1
    bool pointing = false;
    float x = 0, y = 0;                                          // where it points: -1 to 1 across the screen
    Extension extension = Extension::Nunchuk;
    std::array<float, 2> stick{}, right_stick{};                 // of the extension
    std::array<float, 3> extension_acceleration{0, 0, 1};
    float left_trigger = 0, right_trigger = 0;
    uint16_t classic_buttons = 0;                                // as WPADCLStatus.clButton
};
class RemoteSource {                                             // where the state comes from: NUE's input, or a test
public:
    virtual ~RemoteSource() = default;
    virtual RemoteState read(uint32_t index) = 0;
    virtual void rumble(uint32_t index, bool on) = 0;
    virtual void lights(uint32_t index, uint32_t bits) { (void)index; (void)bits; }
    virtual void speaker(uint32_t index, std::span<const uint8_t> data, uint32_t format, uint32_t rate) { (void)index; (void)data; (void)format; (void)rate; }
};
std::unique_ptr<RemoteSource> make_nue_remotes();                // gamepads; the pointer from the mouse, a touch or the right stick

class Input {
public:
    static std::unique_ptr<Input> create(Guest& guest, RemoteSource* remotes, dol::PadSource* pads);      // null: NUE's
    virtual ~Input() = default;
    virtual dol::SerialInterface& serial() = 0;
    virtual std::array<uint8_t, 6> address(uint32_t index) const = 0;       // for Settings::remotes
};

}  // namespace nue::legacy::wii
