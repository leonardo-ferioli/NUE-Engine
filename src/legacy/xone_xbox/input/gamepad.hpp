// Windows.Xbox.Input.Controller, which is also a Gamepad: one of NUE's gamepads as the title sees it.
#pragma once
#include "input/source.hpp"
#include "support/object.hpp"

namespace nue::legacy::xone::xbox::input {

struct IController; struct IGamepad;
class Gamepad final : public XboxObject<Gamepad, Interface<IController>, Interface<IGamepad>> {
public:
    static constexpr const char* kName = "Windows.Xbox.Input.Gamepad";
    static constexpr Guid kIids[] = {kIidNotKnown, {0x082E402C, 0x07DF, 0x45E1, {0xA5, 0xAB, 0xA3, 0x12, 0x7A, 0xF1, 0x97, 0xB5}}};
    explicit Gamepad(nue_gamepad_id pad);
    HResult get_Id(uint64_t* out) { return give_value(uint64_t(pad_), out); }
    HResult get_Type(HString* out) { return give_text(kName, out); }
    HResult get_User(void** out);
    struct Vibration { float left, right, left_trigger, right_trigger; };
    HResult put_Vibration(Vibration v);
    HResult GetCurrentReading(void** out);
private:
    const nue_gamepad_id pad_;
};

}  // namespace nue::legacy::xone::xbox::input
