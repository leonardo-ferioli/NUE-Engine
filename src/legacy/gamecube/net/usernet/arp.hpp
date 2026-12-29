// "Who has this address?" Everybody but the guest is behind one hardware address: that of the network itself.
#pragma once
#include "usernet/bytes.hpp"

#include <array>

namespace nue::legacy::gamecube::usernet {

using Mac = std::array<uint8_t, 6>;
constexpr Mac kMac = {0x02, 0x4E, 0x55, 0x45, 0x00, 0x01};   // given out by nobody: the second bit says so

struct Arp {
    uint32_t sender = 0;                                     // the guest's address, as it says; 0: it has none and asks whether this one is free
    bool answered = false;
    Bytes answer;                                            // without the frame's header
};
bool arp(View request, Arp& out);                            // false: not a question about IPv4 on Ethernet

}  // namespace nue::legacy::gamecube::usernet
