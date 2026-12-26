// Socket options: the numbers and shapes of Windows on one side, this machine's on the other.
#include "host/platform.hpp"

#include <algorithm>

namespace nue::legacy::xone::net::host {
namespace {
constexpr int32_t kSocketLevel = 0xFFFF, kIpLevel = 0, kIpv6Level = 41, kLinger = 0x80, kDontLinger = ~0x80, kExclusive = ~4;

#if !defined(_WIN32)
#if !defined(IPV6_JOIN_GROUP)
#define IPV6_JOIN_GROUP IPV6_ADD_MEMBERSHIP
#define IPV6_LEAVE_GROUP IPV6_DROP_MEMBERSHIP
#endif
#if defined(TCP_KEEPIDLE)
constexpr int kKeepIdle = TCP_KEEPIDLE;
#else
constexpr int kKeepIdle = TCP_KEEPALIVE;
#endif
struct Option { int32_t level, name; int host_level, host_name; };
constexpr Option kNumbers[] = {                             // those that are a number, or a structure that is the same everywhere
    {kSocketLevel, 1, SOL_SOCKET, SO_DEBUG}, {kSocketLevel, 4, SOL_SOCKET, SO_REUSEADDR}, {kSocketLevel, 8, SOL_SOCKET, SO_KEEPALIVE}, {kSocketLevel, 0x10, SOL_SOCKET, SO_DONTROUTE},
    {kSocketLevel, 0x20, SOL_SOCKET, SO_BROADCAST}, {kSocketLevel, 0x100, SOL_SOCKET, SO_OOBINLINE}, {kSocketLevel, 0x1001, SOL_SOCKET, SO_SNDBUF}, {kSocketLevel, 0x1002, SOL_SOCKET, SO_RCVBUF},
    {kTcp, 1, IPPROTO_TCP, TCP_NODELAY}, {kTcp, 3, IPPROTO_TCP, kKeepIdle}, {kTcp, 16, IPPROTO_TCP, TCP_KEEPCNT}, {kTcp, 17, IPPROTO_TCP, TCP_KEEPINTVL},
    {kIpLevel, 3, IPPROTO_IP, IP_TOS}, {kIpLevel, 4, IPPROTO_IP, IP_TTL}, {kIpLevel, 9, IPPROTO_IP, IP_MULTICAST_IF}, {kIpLevel, 10, IPPROTO_IP, IP_MULTICAST_TTL},
    {kIpLevel, 11, IPPROTO_IP, IP_MULTICAST_LOOP}, {kIpLevel, 12, IPPROTO_IP, IP_ADD_MEMBERSHIP}, {kIpLevel, 13, IPPROTO_IP, IP_DROP_MEMBERSHIP},
    {kIpv6Level, 4, IPPROTO_IPV6, IPV6_UNICAST_HOPS}, {kIpv6Level, 9, IPPROTO_IPV6, IPV6_MULTICAST_IF}, {kIpv6Level, 10, IPPROTO_IPV6, IPV6_MULTICAST_HOPS},
    {kIpv6Level, 11, IPPROTO_IPV6, IPV6_MULTICAST_LOOP}, {kIpv6Level, 12, IPPROTO_IPV6, IPV6_JOIN_GROUP}, {kIpv6Level, 13, IPPROTO_IPV6, IPV6_LEAVE_GROUP}, {kIpv6Level, 27, IPPROTO_IPV6, IPV6_V6ONLY}};
const Option* find(int32_t level, int32_t name) {
    for (const Option& o : kNumbers) if (o.level == level && o.name == name) return &o;
    return nullptr;
}
int32_t unknown(int32_t level) { return level == kSocketLevel ? kInvalid : kNoOption; }
bool one_byte(int32_t level, int32_t name) { return (level == kSocketLevel && name == 8) || (level == kTcp && name == 1) || (level == kIpv6Level && name == 27); }       // Windows gives these as a BOOLEAN
#endif
}  // namespace

int32_t set_option(Fd fd, int32_t level, int32_t name, const void* value, int32_t size) {
#if defined(_WIN32)
    return ::setsockopt(Native(fd), level, name, static_cast<const char*>(value), size) ? last_error() : kOk;
#else
    if (!value || size <= 0) return kFault;
    int number = 0;
    std::memcpy(&number, value, size_t(std::min(size, 4)));
    if (level == kSocketLevel && (name == kLinger || name == kDontLinger)) {
        linger l{};
        if (name == kLinger) { if (size < 4) return kFault; l.l_onoff = number & 0xFFFF; l.l_linger = number >> 16; }        // two 16-bit numbers
        return ::setsockopt(Native(fd), SOL_SOCKET, SO_LINGER, &l, sizeof l) ? last_error() : kOk;
    }
    if (level == kSocketLevel && name == kExclusive) return kOk;                         // what these systems do anyway
    const Option* o = find(level, name);
    if (!o) return unknown(level);
    const bool structure = size > 4 && (name == 12 || name == 13);
    if (level == kIpLevel && name == 9) return ::setsockopt(Native(fd), IPPROTO_IP, IP_MULTICAST_IF, &number, 4) ? last_error() : kOk;       // an address
    return ::setsockopt(Native(fd), o->host_level, o->host_name, structure ? value : &number, structure ? socklen_t(size) : sizeof number) ? last_error() : kOk;
#endif
}

int32_t get_option(Fd fd, int32_t level, int32_t name, void* value, int32_t& size) {
#if defined(_WIN32)
    return ::getsockopt(Native(fd), level, name, static_cast<char*>(value), &size) ? last_error() : kOk;
#else
    if (level == kSocketLevel && (name == kLinger || name == kDontLinger)) {
        linger l{};
        socklen_t n = sizeof l;
        if (::getsockopt(Native(fd), SOL_SOCKET, SO_LINGER, &l, &n)) return last_error();
        const int number = name == kLinger ? (l.l_onoff ? 1 : 0) | l.l_linger << 16 : !l.l_onoff;
        if (size < 4) return kFault;
        std::memcpy(value, &number, 4);
        size = 4;
        return kOk;
    }
    const Option* o = find(level, name);
    if (!o) return unknown(level);
    int number = 0;
    socklen_t n = sizeof number;
    if (::getsockopt(Native(fd), o->host_level, o->host_name, &number, &n)) return last_error();
    const int32_t fits = std::min(size, one_byte(level, name) ? 1 : 4);
    if (fits < 1) return kFault;
    std::memcpy(value, &number, size_t(fits));
    size = fits;
    return kOk;
#endif
}

}  // namespace nue::legacy::xone::net::host
