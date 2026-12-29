// Which addresses the guest has, and what they are on the host.
#include "nue_test.h"
#include "usernet/place.hpp"

using namespace nue::legacy;
using namespace nue::legacy::gamecube::usernet;

namespace {
host_sockets::Interface interface_at(uint32_t address, uint32_t mask, uint32_t gateway, bool loopback = false, bool up = true) {
    host_sockets::Interface i;
    i.address = Address::ipv4(address);
    i.mask = mask;
    i.gateway = gateway;
    i.loopback = loopback;
    i.up = up;
    return i;
}
constexpr uint32_t kHere = 0x7F000001;
}  // namespace

TEST_CASE(machine) {
    const host_sockets::Interface all[] = {interface_at(0xC0A80117, 0xFFFFFF00, 0xC0A80101)};
    const Place p = choose(Reach::Machine, all);             // whatever the host has
    CHECK_EQ(p.guest, 0x0A000002u);
    CHECK_EQ(p.gateway, 0x0A000001u);
    CHECK_EQ(p.host, 0u);
    CHECK(p.outside(p.gateway, 80) == Address::ipv4(kHere, 80));
    CHECK(p.outside(0xC0A80105, 80) == Address::ipv4(0xC0A80105, 80));
    CHECK_EQ(p.inside(Address::ipv4(kHere, 80)), p.gateway);
    CHECK(p.is_broadcast(0xFFFFFFFF) && p.is_broadcast(0x0A0000FF) && !p.is_broadcast(0x0A0001FF) && !p.is_broadcast(p.gateway));
}

TEST_CASE(local_network) {
    const host_sockets::Interface all[] = {interface_at(0xC0A80205, 0xFFFFFF00, 0, false, false), interface_at(0xC0A80117, 0xFFFFF000, 0xC0A80101), interface_at(kHere, 0xFF000000, 0, true)};
    const Place p = choose(Reach::LocalNetwork, all);
    CHECK_EQ(p.guest, 0xC0A80117u);
    CHECK_EQ(p.host, 0xC0A80117u);
    CHECK_EQ(p.mask, 0xFFFFF000u);
    CHECK_EQ(p.gateway, 0xC0A80101u);
    CHECK(p.outside(p.gateway, 80) == Address::ipv4(0xC0A80101, 80));
    CHECK(p.is_broadcast(0xC0A80FFF) && !p.is_broadcast(0xC0A801FF));
    CHECK_EQ(p.broadcast(), 0xC0A80FFFu);
}

TEST_CASE(what_is_not_told) {
    const host_sockets::Interface plain[] = {interface_at(0x0A010203, 0, 0)}, first[] = {interface_at(0x0A010201, 0xFFFFFF00, 0)}, none[] = {interface_at(kHere, 0xFF000000, 0, true)};
    CHECK_EQ(choose(Reach::Internet, plain).mask, 0xFFFFFF00u);
    CHECK_EQ(choose(Reach::Internet, plain).gateway, 0x0A010201u);
    CHECK_EQ(choose(Reach::Internet, first).gateway, 0x0A010202u);
    CHECK_EQ(choose(Reach::Internet, none).host, 0u);        // no network: this machine is all there is
    CHECK_EQ(choose(Reach::Internet, {}).guest, 0x0A000002u);
}

TEST_CASE(public_address) {                                  // its network's broadcast address is not near for the host's sockets
    const host_sockets::Interface all[] = {interface_at(0x08080805, 0xFFFFFF00, 0x08080801)};
    CHECK_EQ(choose(Reach::LocalNetwork, all).broadcast(), 0xFFFFFFFFu);
    CHECK_EQ(choose(Reach::Internet, all).broadcast(), 0x080808FFu);
}

TEST_MAIN_BEGIN
RUN(machine);
RUN(local_network);
RUN(what_is_not_told);
RUN(public_address);
TEST_MAIN_END
