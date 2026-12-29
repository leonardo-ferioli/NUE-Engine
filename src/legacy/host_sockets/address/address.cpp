// What kind of address one is, and how far away.
#include "nue_legacy/host_sockets/address.hpp"

#include <algorithm>

namespace nue::legacy::host_sockets {
namespace {
constexpr std::array<uint8_t, 12> kMapped = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0xFF, 0xFF};

bool private_or_link_local(const Address& a) {
    if (a.v6) return (a.bytes[0] == 0xFE && (a.bytes[1] & 0xC0) == 0x80) || (a.bytes[0] & 0xFE) == 0xFC;       // fe80::/10, fc00::/7
    const uint32_t v = a.ipv4();
    return v >> 24 == 10 || v >> 20 == 0xAC1 || v >> 16 == 0xC0A8 || v >> 16 == 0xA9FE;                        // 10/8, 172.16/12, 192.168/16, 169.254/16
}
}  // namespace

bool Address::is_mapped() const { return v6 && std::equal(kMapped.begin(), kMapped.end(), bytes.begin()); }
Address Address::unmapped() const {
    if (!is_mapped()) return *this;
    Address a;
    std::copy_n(bytes.begin() + 12, 4, a.bytes.begin());
    a.port = port;
    return a;
}
bool Address::is_any() const {
    const Address a = unmapped();
    return std::all_of(a.bytes.begin(), a.bytes.end(), [](uint8_t b) { return b == 0; });
}
bool Address::is_loopback() const {
    const Address a = unmapped();
    if (!a.v6) return a.bytes[0] == 127;
    return a.bytes[15] == 1 && std::all_of(a.bytes.begin(), a.bytes.end() - 1, [](uint8_t b) { return b == 0; });
}
bool Address::is_multicast() const {
    const Address a = unmapped();
    return a.v6 ? a.bytes[0] == 0xFF : a.bytes[0] >> 4 == 0xE;
}
bool Address::is_broadcast() const {
    const Address a = unmapped();
    return !a.v6 && a.ipv4() == 0xFFFFFFFF;
}

bool reachable(const Address& address, Reach reach) {
    const Address a = address.unmapped();
    if (reach == Reach::Internet || a.is_any() || a.is_loopback()) return true;
    return reach == Reach::LocalNetwork && (private_or_link_local(a) || a.is_multicast() || a.is_broadcast());
}

}  // namespace nue::legacy::host_sockets
