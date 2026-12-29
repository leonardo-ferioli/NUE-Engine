// What the two halves of interfaces() share: the order of the list, and the files of a Unix that say where packets and questions go.
#pragma once
#include "nue_legacy/host_sockets/socket.hpp"

namespace nue::legacy::host_sockets::host {

// First the interfaces that are up and have a gateway, then the ones that are up, then the others, last the loopback. Otherwise as the system has them.
void sort_by_use(std::vector<Interface>& list);

struct Route { std::string interface_name; uint32_t gateway; };
std::vector<Route> default_routes(std::string_view table);          // of /proc/net/route, the best one first
std::vector<Address> name_servers_of(std::string_view text);        // of /etc/resolv.conf

}  // namespace nue::legacy::host_sockets::host
