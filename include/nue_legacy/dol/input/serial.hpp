// The serial interface (SI): four ports with a controller, or something else that answers commands of a few bytes. The Game Boy Advance cable is one of them.
#pragma once
#include "nue_legacy/dol/bridge/bus.hpp"

#include <memory>
#include <span>

namespace nue::legacy::dol {

class SiDevice {
public:
    virtual ~SiDevice() = default;
    virtual uint32_t transfer(std::span<const uint8_t> command, std::span<uint8_t> reply) = 0;       // bytes answered; 0: nobody is there
    virtual bool poll(uint32_t output, uint32_t& high, uint32_t& low) = 0;                           // the 8 bytes the hardware asks for by itself; false: no answer
};

// The registers at 0x0C006400 (0x0D006400 on the Wii).
class SerialInterface : public Device {
public:
    static std::unique_ptr<SerialInterface> create(Machine machine);
    static constexpr uint32_t kBytes = 0x100;
    virtual void connect(uint32_t port, SiDevice* device) = 0;      // null: nothing
    virtual void field() = 0;                                       // a video field begins: ports whose polling is on are asked, and the interrupt is raised
};

// A GameCube controller. Values as the console's: sticks 0-255 around 128, triggers 0-255.
struct PadState {
    enum : uint16_t { Left = 1, Right = 2, Down = 4, Up = 8, Z = 0x10, R = 0x20, L = 0x40, A = 0x100, B = 0x200, X = 0x400, Y = 0x800, Start = 0x1000 };
    bool connected = false;
    uint16_t buttons = 0;
    uint8_t stick_x = 128, stick_y = 128, c_x = 128, c_y = 128, left = 0, right = 0;
};
class PadSource {                                                   // where the state comes from: NUE's input, or a test
public:
    virtual ~PadSource() = default;
    virtual PadState read(uint32_t port) = 0;
    virtual void rumble(uint32_t port, bool on) = 0;
};
std::unique_ptr<PadSource> make_nue_pads();                         // the host's gamepads in the order they are connected, with the triggers' click near the end
std::unique_ptr<SiDevice> make_controller(PadSource& source, uint32_t port);

}  // namespace nue::legacy::dol
