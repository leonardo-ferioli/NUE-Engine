// Internet addresses in the title's layout: BSD's, with a length byte in front and the console's virtual port behind. Numbers in network order, as the title has them.
#pragma once
#include "nue_legacy/ps4/net/network.hpp"

#include <cstdint>
#include <string>

namespace nue::legacy::ps4::net {

inline constexpr uint8_t kInet = 2;
struct SocketAddress {                     // SceNetSockaddrIn
    uint8_t length = 16, family = kInet;
    uint16_t port = 0;
    uint32_t address = 0;
    uint16_t virtual_port = 0;             // of the peer to peer sockets, which share one real port
    uint8_t zero[6] = {};
};
static_assert(sizeof(SocketAddress) == 16);

Reach reach_needed(uint32_t address);      // how far a socket has to go to get there
std::string text_of(uint32_t address);     // "192.168.1.2"
bool parse(const char* text, uint32_t& out);          // four decimal numbers; nothing else, as sceNetInetPton

}  // namespace nue::legacy::ps4::net
