// The interfaces of Linux, Android, macOS and iOS.
#include "system/platform.hpp"

#if !defined(_WIN32)
#include "system/adapters.hpp"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <ifaddrs.h>
#include <net/if.h>
#if defined(__linux__)
#include <netpacket/packet.h>
#elif defined(__APPLE__)
#include <net/if_dl.h>
#endif

namespace nue::legacy::host_sockets {
namespace {
std::string file(const char* path) {                        // empty when it is not there, or not for us: an application of Android sees neither of the two
    std::string text;
    if (std::FILE* f = std::fopen(path, "rb")) {
        char room[4096];
        while (const size_t n = std::fread(room, 1, sizeof room, f)) text.append(room, n);
        std::fclose(f);
    }
    return text;
}
bool hardware(const sockaddr* a, std::array<uint8_t, 6>& mac) {
#if defined(__linux__)
    if (a->sa_family != AF_PACKET) return false;
    sockaddr_ll s;
    std::memcpy(&s, a, sizeof s);
    if (s.sll_halen != 6) return false;
    std::memcpy(mac.data(), s.sll_addr, 6);
    return true;
#elif defined(__APPLE__)
    if (a->sa_family != AF_LINK) return false;
    const auto* s = reinterpret_cast<const sockaddr_dl*>(a);
    if (s->sdl_alen != 6) return false;
    std::memcpy(mac.data(), LLADDR(s), 6);
    return true;
#else
    static_cast<void>(a); static_cast<void>(mac);
    return false;
#endif
}
}  // namespace

std::vector<Interface> interfaces() {
    std::vector<Interface> list;
    ifaddrs* all = nullptr;
    if (::getifaddrs(&all)) return list;
    for (const ifaddrs* i = all; i; i = i->ifa_next) {
        if (!i->ifa_addr || i->ifa_addr->sa_family != AF_INET) continue;
        Interface x;
        x.name = i->ifa_name;
        x.address = host::from_native(i->ifa_addr);
        x.address.port = 0;
        if (i->ifa_netmask) {                               // some systems leave its family out
            sockaddr_in mask;
            std::memcpy(&mask, i->ifa_netmask, sizeof mask);
            x.mask = ntohl(mask.sin_addr.s_addr);
        }
        x.up = i->ifa_flags & IFF_UP && i->ifa_flags & IFF_RUNNING;
        x.loopback = (i->ifa_flags & IFF_LOOPBACK) != 0;
        list.push_back(std::move(x));
    }
    for (const ifaddrs* i = all; i; i = i->ifa_next) {
        std::array<uint8_t, 6> mac;
        if (!i->ifa_addr || !hardware(i->ifa_addr, mac)) continue;
        for (Interface& x : list) if (x.name == i->ifa_name) x.mac = mac;
    }
    ::freeifaddrs(all);
#if defined(__linux__)
    for (const host::Route& r : host::default_routes(file("/proc/net/route")))
        for (Interface& x : list) if (x.name == r.interface_name && !x.gateway) x.gateway = r.gateway;
#endif
    host::sort_by_use(list);
    return list;
}

std::vector<Address> name_servers() { return host::name_servers_of(file("/etc/resolv.conf")); }

}  // namespace nue::legacy::host_sockets
#endif
