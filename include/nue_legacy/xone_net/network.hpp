// The network of an Xbox One title: ws2_32.dll over the sockets of this machine. A module of its own next to nue::legacy_xone (docs/LEGACY_XONE_NET.md).
//
//   xone::net::add_network();                                          // before load_image; the title sees a network where nobody answers
//   xone::net::add_network({.reach = xone::net::Reach::LocalNetwork});  // and this one can play with others in the house
#pragma once
#include <cstdint>
#include <string>

namespace nue::legacy::xone::net {

// How far the title's sockets go. What is farther answers as on a machine without that network: WSAENETUNREACH, and names are not found.
enum class Reach : uint8_t {
    Machine,                // only itself. Nothing listens outside this machine, so no firewall asks
    LocalNetwork,           // private, link-local, multicast and broadcast addresses too
    Internet                // everything, and the system's resolver for names. A title of the console has no servers left to find: only for those with their own
};
struct NetworkConfig {
    Reach reach = Reach::Machine;
    std::string host_name = "console";      // gethostname
};
void add_network(const NetworkConfig& config = {});

}  // namespace nue::legacy::xone::net
