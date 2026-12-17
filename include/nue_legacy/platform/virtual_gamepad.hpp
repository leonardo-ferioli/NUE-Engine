// A synthetic gamepad for platform::Input: the touch controls (or any other source that is not a device) publish a pad, and the layers above (DirectInput, the
// mods) see it like a real one. Two pieces:
//   VirtualGamepad   the state of the pad (axes, buttons, hats, connected), set from any thread
//   VirtualPadInput  an Input that wraps another Input (the NUE one) and adds the pad to gamepads() / gamepad_state(), with pad_added / pad_removed and
//                    pad_axis / pad_button / pad_hat events built from the changes of the state between two pumps (the scheme NueInput uses for real pads)
//
// The host wraps the Input it gives the Win32 layer:   VirtualPadInput pad_input(*services.input, virtual_pad);  Win32Facade facade(p, options, &pad_input);
// Layout of the pad (the raw joystick layout DirectInput presents as DIJOYSTATE, like every GamepadInfo of this API):
//   axes[0] X (left stick X, steering)   axes[1] Y (left stick Y)   axes[2] right stick X   axes[3] right stick Y   axes[4] left trigger   axes[5] right trigger
//   -32768..32767, up/left negative, triggers 0..32767;   buttons: bit i = joystick button i (0..31);   hats[i]: mask 1 up, 2 right, 4 down, 8 left
// The game lists its devices once, when it starts: the pad has to be connected before that to be seen (set_connected(false) is a pad that is unplugged).
#pragma once
#include "nue_legacy/platform/input.hpp"
#include <functional>
#include <mutex>
#include <string>
#include <utility>

namespace nue::legacy::platform {

class VirtualGamepad {
public:
    // Instance id of the pad: far above the ids a backend hands out (they count up from 1).
    static constexpr GamepadId kId = 0x40000001u;

    explicit VirtualGamepad(std::string name = "Virtual gamepad") : name_(std::move(name)) {}

    void set_connected(bool connected);
    void set_axis(uint32_t index, int16_t value);                   // index 0..7; others are ignored
    void set_button(uint32_t index, bool down);                     // index 0..31
    void set_hat(uint32_t index, uint8_t mask);                     // index 0..3
    void release_all();                                             // every axis, button and hat back to rest (the connected flag stays)

    bool connected() const;
    GamepadInfo info() const;                                       // 6 axes, 32 buttons, 1 hat, xbox style
    GamepadState state() const;

private:
    mutable std::mutex m_;
    std::string name_;
    bool connected_ = false;
    GamepadState state_;
};

class VirtualPadInput final : public Input {
public:
    // `base` and `pad` must outlive this object. `now` gives the time of the events the pad makes (the domain of Clock::time_ns); empty: the steady clock.
    VirtualPadInput(Input& base, VirtualGamepad& pad, std::function<int64_t()> now = {});
    ~VirtualPadInput() override;

    void pump() override;
    const uint8_t* key_state() override { return base_.key_state(); }
    uint32_t mouse_state(float* x, float* y) override { return base_.mouse_state(x, y); }
    uint32_t mouse_relative(float* dx, float* dy) override { return base_.mouse_relative(dx, dy); }
    bool mouse_present() override { return base_.mouse_present(); }
    uint32_t keyboards() override { return base_.keyboards(); }
    std::vector<GamepadInfo> gamepads() override;
    bool gamepad_state(GamepadId id, GamepadState& out) override;
    uint32_t add_listener(Listener listener) override;
    void remove_listener(uint32_t id) override;

private:
    void deliver(const InputEvent& event);

    Input& base_;
    VirtualGamepad& pad_;
    std::function<int64_t()> now_;
    uint32_t forwarder_ = 0;                                        // our listener on `base_`: its events go to ours
    std::mutex m_;
    std::vector<std::pair<uint32_t, Listener>> listeners_;
    uint32_t next_listener_ = 1;
    bool announced_ = false;                                        // pad_added was sent and pad_removed was not
    GamepadState seen_;                                             // the state the listeners have been told about
};

}  // namespace nue::legacy::platform
