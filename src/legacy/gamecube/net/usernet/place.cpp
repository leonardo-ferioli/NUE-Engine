#include "usernet/place.hpp"

namespace nue::legacy::gamecube::usernet {
namespace {
constexpr uint32_t kThisMachine = 0x7F000001;
}  // namespace

Address Place::outside(uint32_t address, uint16_t port) const { return Address::ipv4(!host && address == gateway ? kThisMachine : address, port); }
uint32_t Place::inside(const Address& from) const { return !host && from.is_loopback() ? gateway : from.ipv4(); }
bool Place::is_broadcast(uint32_t address) const { return address == 0xFFFFFFFF || (~mask && address == (guest | ~mask)); }

// That of its own network goes out through the right one of the host's interfaces; 255.255.255.255 goes where the system likes.
uint32_t Place::broadcast() const {
    const uint32_t all = host | ~mask;
    return host && ~mask && host_sockets::reachable(Address::ipv4(all), reach) ? all : 0xFFFFFFFF;
}

Place choose(Reach reach, std::span<const host_sockets::Interface> interfaces) {
    Place place;
    place.reach = reach;
    if (reach == Reach::Machine) return place;
    for (const host_sockets::Interface& i : interfaces) {
        if (!i.up || i.loopback || i.address.v6 || i.address.is_any()) continue;
        place.host = place.guest = i.address.ipv4();
        place.mask = i.mask ? i.mask : 0xFFFFFF00;
        place.gateway = i.gateway;
        if (!place.gateway) {                                // not told: the one that most networks have, unless it is the guest itself
            const uint32_t first = (place.guest & place.mask) | 1;
            place.gateway = first == place.guest ? first + 1 : first;
        }
        return place;
    }
    return place;                                            // no network: the same as nearer
}

}  // namespace nue::legacy::gamecube::usernet
