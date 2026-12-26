#include "input/gamepad.hpp"
#include "system/user.hpp"

namespace nue::legacy::xone::xbox::input {
namespace {
struct IGamepadReading;
class GamepadReading final : public XboxObject<GamepadReading, Interface<IGamepadReading>> {
public:
    static constexpr const char* kName = "Windows.Xbox.Input.GamepadReading";
    static constexpr Guid kIids[] = {kIidNotKnown};
    explicit GamepadReading(const PadState& s) : s_(s) {
        using R = GamepadReading;
        Interface<IGamepadReading>::vtable = vtable_partial<Interface<IGamepadReading>, 40, NUE_XONE_IINSPECTABLE(R), &R::get_Timestamp, Unseen{},
            &R::pressed<NUE_PAD_DPAD_UP>, &R::pressed<NUE_PAD_DPAD_DOWN>, &R::pressed<NUE_PAD_DPAD_LEFT>, &R::pressed<NUE_PAD_DPAD_RIGHT>, &R::pressed<NUE_PAD_START>, &R::pressed<NUE_PAD_BACK>,
            &R::pressed<NUE_PAD_LEFT_STICK>, &R::pressed<NUE_PAD_RIGHT_STICK>, &R::pressed<NUE_PAD_LEFT_SHOULDER>, &R::pressed<NUE_PAD_RIGHT_SHOULDER>,
            &R::pressed<NUE_PAD_SOUTH>, &R::pressed<NUE_PAD_EAST>, &R::pressed<NUE_PAD_WEST>, &R::pressed<NUE_PAD_NORTH>,
            &R::axis<&PadState::left_trigger>, &R::axis<&PadState::right_trigger>, &R::axis<&PadState::left_x>, &R::axis<&PadState::left_y>, &R::axis<&PadState::right_x>, &R::axis<&PadState::right_y>>("IGamepadReading");
    }
    HResult get_Timestamp(uint64_t* out) { return give_value(s_.timestamp, out); }
    template <nue_gamepad_button B> HResult pressed(bool* out) { return give_value(bool(s_.buttons >> B & 1), out); }
    template <float PadState::* A> HResult axis(float* out) { return give_value(s_.*A, out); }
private:
    const PadState s_;
};
}  // namespace

Gamepad::Gamepad(nue_gamepad_id pad) : pad_(pad) {
    Interface<IController>::vtable = vtable_partial<Interface<IController>, 16, NUE_XONE_IINSPECTABLE(Gamepad), &Gamepad::get_Id, &Gamepad::get_Type, &Gamepad::get_User>("IController");
    Interface<IGamepad>::vtable = vtable_partial<Interface<IGamepad>, 16, NUE_XONE_IINSPECTABLE(Gamepad), &Gamepad::put_Vibration, &Gamepad::GetCurrentReading>("IGamepad");
}
HResult Gamepad::get_User(void** out) { return give(system::user_reference().detach(), out); }        // every controller is the one profile's
HResult Gamepad::put_Vibration(Vibration v) { rumble(pad_, v.left, v.right, v.left_trigger, v.right_trigger); return S_Ok; }
HResult Gamepad::GetCurrentReading(void** out) { return give(make<GamepadReading>(read_pad(pad_))->guest(), out); }

}  // namespace nue::legacy::xone::xbox::input
