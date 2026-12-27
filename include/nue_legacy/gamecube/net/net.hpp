// The GameCube's links: the Broadband Adapter (Ethernet frames, answered by a small network inside the layer that turns the guest's UDP and TCP into sockets of the
// host), and the cable to a Game Boy Advance.
#pragma once
#include "nue_legacy/dol/bridge/bus.hpp"
#include "nue_legacy/dol/input/serial.hpp"
#include "nue_legacy/dol/system/expansion.hpp"
#include "nue_legacy/host_sockets/address.hpp"

#include <functional>
#include <memory>
#include <span>

namespace nue::legacy::gamecube {

using host_sockets::Reach;                       // how far the guest's packets may go. The default everywhere: Machine
struct NetDesc { Reach reach = Reach::Machine; uint8_t mac[6] = {0x00, 0x09, 0xBF, 0x01, 0x02, 0x03}; };
class Broadband : public dol::ExiDevice {                               // channel 0, slot 2
public:
    static std::unique_ptr<Broadband> create(dol::Machine machine, const NetDesc& desc, std::function<void()> interrupt_changed);
    virtual void pump() = 0;                                            // takes what arrived; called once a field
};

// The other end of the cable, whoever it is: the gba console of NUE, or a test. Commands 0xFF reset, 0x00 status, 0x14 read, 0x15 write.
class JoyBus {
public:
    virtual ~JoyBus() = default;
    virtual uint32_t exchange(std::span<const uint8_t> command, std::span<uint8_t> reply) = 0;       // bytes answered; 0: no console there
};
std::unique_ptr<dol::SiDevice> make_gba_cable(JoyBus& other_end);

}  // namespace nue::legacy::gamecube
