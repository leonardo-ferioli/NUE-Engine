// The GameCube's four controller ports on the guest's bus.
#pragma once
#include "nue_legacy/dol/bridge/guest.hpp"
#include "nue_legacy/dol/input/serial.hpp"

#include <memory>

namespace nue::legacy::gamecube {

class Input {
public:
    static std::unique_ptr<Input> create(dol::Guest& guest, dol::PadSource* source);      // null: NUE's gamepads
    virtual ~Input() = default;
    virtual dol::SerialInterface& serial() = 0;                                           // field() is called from the video interface's on_field
};
std::unique_ptr<dol::SiDevice> make_keyboard();                                           // of Phantasy Star Online, from the host's keyboard
std::unique_ptr<dol::SiDevice> make_wheel(dol::PadSource& source, uint32_t port);         // Logitech Speed Force
std::unique_ptr<dol::SiDevice> make_bongos(dol::PadSource& source, uint32_t port);        // a standard controller with its own buttons and a microphone in the trigger

}  // namespace nue::legacy::gamecube
