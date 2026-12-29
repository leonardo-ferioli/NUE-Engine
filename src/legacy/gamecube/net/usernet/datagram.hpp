// UDP between the guest and the network: the eight bytes before the data.
#pragma once
#include "usernet/link.hpp"

namespace nue::legacy::gamecube::usernet {

struct Datagram { uint16_t from = 0, to = 0; View data; };
Look look_at(const Packet& packet, Datagram& out);
void send_datagram(Link& link, uint32_t from, uint16_t from_port, uint32_t to, uint16_t to_port, View data);

}  // namespace nue::legacy::gamecube::usernet
