// The synthetic gamepad (platform/virtual_gamepad.hpp): a pad that no device owns, wrapped around another Input, seen by listeners and by DirectInput like a real one.
#include "nue_legacy/dinput.hpp"
#include "nue_legacy/platform/null_services.hpp"
#include "nue_legacy/platform/virtual_gamepad.hpp"
#include "test_support.hpp"
#include <cstring>
#include <vector>

using namespace nue::legacy::platform;
namespace ldi = nue::legacy::dinput;

static void test_virtual_gamepad() {
    null::NullInput base;
    VirtualGamepad pad("Touch controls");
    int64_t fake_time = 5000;
    VirtualPadInput input(base, pad, [&] { return fake_time += 1000; });

    // Not connected: nothing is listed, and no state can be read.
    CHECK(input.gamepads().empty());
    GamepadState state;
    CHECK(!input.gamepad_state(VirtualGamepad::kId, state));

    std::vector<InputEvent> seen;
    const uint32_t listener = input.add_listener([&](const InputEvent& e) { seen.push_back(e); });
    pad.set_axis(0, 12000);                                   // set before the pad is connected: reported once it is
    pad.set_connected(true);
    input.pump();
    auto pads = input.gamepads();
    CHECK(pads.size() == 1 && pads[0].id == VirtualGamepad::kId && pads[0].name == "Touch controls" && pads[0].axes == 6 && pads[0].buttons == 32 && pads[0].connected);
    CHECK(seen.size() == 2 && seen[0].kind == InputEventKind::pad_added && seen[0].pad == VirtualGamepad::kId);
    CHECK(seen[1].kind == InputEventKind::pad_axis && seen[1].code == 0 && seen[1].value == 12000);       // an event for what differs from rest

    // Changes become events, only the ones that changed, in the order axes, buttons, hats.
    seen.clear();
    pad.set_axis(5, 20000);                                   // throttle (right trigger)
    pad.set_button(3, true);
    pad.set_hat(0, 2);
    input.pump();
    CHECK(seen.size() == 3 && seen[0].kind == InputEventKind::pad_axis && seen[0].code == 5 && seen[0].value == 20000);
    CHECK(seen[1].kind == InputEventKind::pad_button && seen[1].code == 3 && seen[1].value == 1);
    CHECK(seen[2].kind == InputEventKind::pad_hat && seen[2].code == 0 && seen[2].value == 2);
    CHECK(seen[0].time_ns < seen[1].time_ns || seen[0].time_ns == seen[1].time_ns);
    seen.clear();
    input.pump();
    CHECK(seen.empty());                                      // nothing changed: nothing said
    CHECK(input.gamepad_state(VirtualGamepad::kId, state));
    CHECK(state.axes[0] == 12000 && state.axes[5] == 20000 && state.buttons == (1u << 3) && state.hats[0] == 2);
    pad.set_axis(9, 1); pad.set_button(40, true); pad.set_hat(7, 1);        // out of range: ignored
    input.pump();
    CHECK(seen.empty());

    // Events of the wrapped Input still come through, in order, and so do its devices.
    null::NullInput& real = base;
    GamepadInfo info; info.name = "Real pad"; info.axes = 6; info.buttons = 12;
    const GamepadId real_pad = real.add_pad(info);
    input.pump();
    CHECK(input.gamepads().size() == 2);
    GamepadState real_state;
    CHECK(input.gamepad_state(real_pad, real_state));
    CHECK(real_pad != VirtualGamepad::kId);
    seen.clear();
    InputEvent key; key.kind = InputEventKind::key; key.code = 4; key.value = 1; key.time_ns = 1;
    real.push(key);
    input.pump();
    CHECK(seen.size() == 1 && seen[0].kind == InputEventKind::key && input.key_state()[4] == 1);

    // Unplugged: pad_removed, and the pad is gone from the lists.
    seen.clear();
    pad.release_all();
    pad.set_connected(false);
    input.pump();
    CHECK(seen.size() == 1 && seen[0].kind == InputEventKind::pad_removed && seen[0].pad == VirtualGamepad::kId);
    CHECK(input.gamepads().size() == 1 && !input.gamepad_state(VirtualGamepad::kId, state));
    input.remove_listener(listener);

    // DirectInput over it: the pad is a game controller whose DIJOYSTATE follows the pad.
    null::NullClock clock;
    pad.set_connected(true);
    input.pump();
    ldi::DirectInput di(input, clock, [](uint32_t) { return true; });
    auto controllers = di.enum_devices(ldi::devclass::game_controller, ldi::enumflag::attached_only);
    CHECK(controllers.size() == 2);
    std::shared_ptr<ldi::Device> joy;
    for (const auto& d : controllers) if (d.instance_name == "Touch controls") CHECK_EQ(di.create_device(d.instance, joy), ldi::hr::ok);
    CHECK(joy != nullptr);
    if (joy) {
        CHECK_EQ(joy->set_data_format(ldi::standard_joystick_format(true)), ldi::hr::ok);
        CHECK_EQ(joy->set_cooperative_level(0, ldi::coop::nonexclusive | ldi::coop::background), ldi::hr::ok);
        CHECK_EQ(joy->acquire(), ldi::hr::ok);
        pad.set_axis(0, 32767);                               // steering full right
        pad.set_axis(5, 32767);                               // full throttle
        pad.set_button(1, true);                              // brake
        input.pump();
        std::vector<uint8_t> js(272);
        CHECK_EQ(joy->get_device_state(nue::legacy::win32::MutableBytes(reinterpret_cast<std::byte*>(js.data()), js.size())), ldi::hr::ok);
        int32_t x = 0, z = 0;
        std::memcpy(&x, &js[0], 4); std::memcpy(&z, &js[8], 4);
        CHECK(x >= 65000 && z >= 65000);                      // X (steering) and Z (throttle) at the end of the default range 0..65535
        CHECK(js[48 + 1] == 0x80 && js[48 + 0] == 0);         // button 1 down, button 0 not
    }
}
REGISTER_TEST("virtual_gamepad", test_virtual_gamepad);
