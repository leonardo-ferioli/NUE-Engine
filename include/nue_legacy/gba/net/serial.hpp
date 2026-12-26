// The serial port of the Game Boy Advance, and what is at the other end of the cable.
#pragma once
#include "nue_legacy/gba/parts.hpp"

#include <array>
#include <memory>
#include <vector>

namespace nue::legacy::gba {

// The other end. The port calls it when a transfer ends, with guest time already there.
class Peer {
public:
    virtual ~Peer() = default;
    virtual uint32_t player() = 0;                                                          // 0: the parent
    virtual bool connected() = 0;
    virtual uint32_t normal(uint32_t out, uint32_t bits) = 0;                               // 8 or 32
    virtual std::array<uint16_t, 4> multi(uint16_t out) = 0;                                // 0xFFFF for a console that is not there
    virtual bool joy_command(uint8_t command, std::array<uint8_t, 5>& data) { (void)command; (void)data; return false; }
};
std::unique_ptr<Peer> create_no_peer();                                                     // a port with nothing in it
std::unique_ptr<SerialPort> create_serial_port(Peer& peer);
// Two to four consoles in one program: peers that wait for each other. For tests and for one machine.
std::vector<std::unique_ptr<Peer>> create_cable(uint32_t consoles);

}  // namespace nue::legacy::gba
