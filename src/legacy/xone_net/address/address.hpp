// Addresses as the guest lays them out (sockaddr_in, sockaddr_in6 of Windows), their text, and how far each is.
#pragma once
#include "nue_legacy/xone_net/network.hpp"

#include <cstring>
#include <string>
#include <string_view>

namespace nue::legacy::xone::net {

constexpr uint16_t swap16(uint16_t v) { return uint16_t(v << 8 | v >> 8); }
constexpr uint32_t swap32(uint32_t v) { return v << 24 | (v & 0xFF00) << 8 | (v >> 8 & 0xFF00) | v >> 24; }

struct Address {
    uint16_t family = 0, port = 0;                          // port and address: in network order, as in memory
    union { struct { uint32_t v4; uint8_t zero[8]; }; struct { uint32_t flow; uint8_t v6[16]; uint32_t scope; }; };
    Address() : flow(0), v6{}, scope(0) {}
    int32_t size() const { return family == 23 ? 28 : 16; }

    static Address ipv4(uint32_t host_order, uint16_t port = 0) { Address a; a.family = 2; a.port = swap16(port); a.v4 = swap32(host_order); return a; }
    static Address ipv6(const uint8_t (&bytes)[16], uint16_t port = 0) { Address a; a.family = 23; a.port = swap16(port); std::memcpy(a.v6, bytes, 16); return a; }
    static Address any(int32_t family) { Address a; a.family = uint16_t(family); return a; }
    static Address loopback(int32_t family);
    bool is_any() const;
    bool is_mapped() const;                                 // ::ffff:a.b.c.d
    uint32_t ipv4_part() const;                             // host order; of an IPv4 or a mapped address
};
static_assert(sizeof(Address) == 28);

int32_t read_address(const void* from, int32_t size, int32_t family, Address& out);              // 0 or an Error
void write_address(const Address& a, void* to, int32_t* size);                                    // as much as fits; *size: the whole
bool reachable(const Address& a, Reach reach);

// Text. parse_v4_loose: what inet_addr takes ("1.2", "0x7f000001"); the others take only the usual forms.
bool parse_v4_loose(std::string_view text, uint32_t& network_order);
bool parse_v4(std::string_view text, uint32_t& network_order);
bool parse_v6(std::string_view text, uint8_t (&out)[16], uint32_t& scope);
std::string text_v4(uint32_t network_order);
std::string text_v6(const uint8_t (&bytes)[16], uint32_t scope = 0);

}  // namespace nue::legacy::xone::net
