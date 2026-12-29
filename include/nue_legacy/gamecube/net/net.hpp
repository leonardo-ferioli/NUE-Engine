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
#include <vector>

namespace nue::legacy::gamecube {

using host_sockets::Reach;                       // how far the guest's packets may go. The default everywhere: Machine
struct NetDesc {
    Reach reach = Reach::Machine;
    uint8_t mac[6] = {0x00, 0x09, 0xBF, 0x01, 0x02, 0x03};
    // Ports where others find the game although it has not sent them anything yet: a game that waits to be called by those in its network. A port knows its game's. The
    // host has to have them free; ports from which the game sends need not be named.
    std::vector<uint16_t> udp_ports, tcp_ports;
};
// Channel 0, slot 2. Its interrupt does not come there: on the console the line leads to channel 2, so whoever is told that it changed looks at interrupt() for the
// interrupt of that channel.
class Broadband : public dol::ExiDevice {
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
// How long such an exchange is on the cable, in ticks of a clock of that rate. The serial interface ends its transfer after that time: games that talk to both sides
// count on it.
uint64_t gba_cable_ticks(uint32_t command_bytes, uint32_t reply_bytes, uint64_t rate);

}  // namespace nue::legacy::gamecube
