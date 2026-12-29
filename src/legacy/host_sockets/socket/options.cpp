// Options as plain numbers. What a host answers in another unit is turned back; what it does not know, although BSD has it, is remembered here and has no effect.
#include "system/platform.hpp"

namespace nue::legacy::host_sockets {
namespace {
enum class Kind : uint8_t { Flag, Size, Number };
struct Known {
    int level, name;
    Kind kind;
    bool streams, datagrams;                                // elsewhere it is an option that does not exist
    bool host_streams, host_datagrams;                      // whether this host takes it
};
#if defined(_WIN32)
constexpr bool kBsd = false;
#else
constexpr bool kBsd = true;
#endif

Known find(Option option, bool v6) {
    switch (option) {
    // Windows' SO_REUSEADDR lets a second listener take a port that is in use. What BSD means by it, a port with old connections that wait to die, Windows allows anyway.
    case Option::ReuseAddress: return {SOL_SOCKET, SO_REUSEADDR, Kind::Flag, true, true, kBsd, true};
#if defined(SO_REUSEPORT)
    case Option::ReusePort: return {SOL_SOCKET, SO_REUSEPORT, Kind::Flag, true, true, true, true};
#else
    case Option::ReusePort: return {SOL_SOCKET, SO_REUSEADDR, Kind::Flag, true, true, false, true};
#endif
    case Option::Broadcast: return {SOL_SOCKET, SO_BROADCAST, Kind::Flag, true, true, kBsd, true};
    case Option::KeepAlive: return {SOL_SOCKET, SO_KEEPALIVE, Kind::Flag, true, true, true, kBsd};
    case Option::InlineUrgent: return {SOL_SOCKET, SO_OOBINLINE, Kind::Flag, true, true, true, kBsd};
    case Option::NoDelay: return {IPPROTO_TCP, TCP_NODELAY, Kind::Flag, true, false, true, true};
    case Option::SendBuffer: return {SOL_SOCKET, SO_SNDBUF, Kind::Size, true, true, true, true};
    case Option::ReceiveBuffer: return {SOL_SOCKET, SO_RCVBUF, Kind::Size, true, true, true, true};
    case Option::TimeToLive: return v6 ? Known{IPPROTO_IPV6, IPV6_UNICAST_HOPS, Kind::Number, true, true, true, true} : Known{IPPROTO_IP, IP_TTL, Kind::Number, true, true, true, true};
    case Option::TypeOfService: return v6 ? Known{IPPROTO_IPV6, IPV6_TCLASS, Kind::Number, true, true, true, true} : Known{IPPROTO_IP, IP_TOS, Kind::Number, true, true, true, true};
    case Option::MulticastTimeToLive:
        return v6 ? Known{IPPROTO_IPV6, IPV6_MULTICAST_HOPS, Kind::Number, false, true, true, true} : Known{IPPROTO_IP, IP_MULTICAST_TTL, Kind::Number, false, true, true, true};
    case Option::MulticastLoop:
        return v6 ? Known{IPPROTO_IPV6, IPV6_MULTICAST_LOOP, Kind::Flag, false, true, true, true} : Known{IPPROTO_IP, IP_MULTICAST_LOOP, Kind::Flag, false, true, true, true};
    case Option::Linger: break;
    }
    return {0, 0, Kind::Number, false, false, false, false};
}
constexpr uint32_t bit(Option option) { return 1u << uint32_t(option); }

Error write(intptr_t fd, int level, int name, const void* value, socklen_t size) {
    return ::setsockopt(host::Fd(fd), level, name, static_cast<const char*>(value), size) ? host::last_error() : Error::None;
}
}  // namespace

Error Socket::set(Option option, int32_t value) {
    if (!is_open()) return Error::NotSocket;
    if (option == Option::Linger) {
        if (value < -1 || value > 0xFFFF) return Error::Invalid;
        // Only 0 is the host's affair: the reset. With more seconds than that Linux would hold the thread that closes and Windows would not close; closing with the rest sent
        // in the background is what they do anyway. Who has to wait like the console does it before close().
        linger l{};
        l.l_onoff = value == 0;
#if defined(SO_LINGER_SEC)
        const int name = SO_LINGER_SEC;
#else
        const int name = SO_LINGER;
#endif
        const Error e = type_ == Type::Stream ? write(fd_, SOL_SOCKET, name, &l, sizeof l) : Error::None;
        if (e == Error::None) linger_ = value;
        return e;
    }
    const Known o = find(option, v6_);
    const bool stream = type_ == Type::Stream;
    if (stream ? !o.streams : !o.datagrams) return Error::OptionNotSupported;
    if (o.kind == Kind::Size && value <= 0) return Error::Invalid;
    if (o.kind == Kind::Number && (value < 0 || value > 255)) return Error::Invalid;
    if (o.kind == Kind::Flag) {
        value = value != 0;
        kept_ = value ? kept_ | bit(option) : kept_ & ~bit(option);
        if (stream ? !o.host_streams : !o.host_datagrams) return Error::None;
    }
    const int number = value;
    const Error e = write(fd_, o.level, o.name, &number, sizeof number);
#if defined(_WIN32)
    if (option == Option::TypeOfService) { type_of_service_ = uint8_t(value); return Error::None; }       // Windows leaves the marking of packets to the administrator
#endif
    return e;
}

Error Socket::get(Option option, int32_t& value) const {
    value = 0;
    if (!is_open()) return Error::NotSocket;
    if (option == Option::Linger) { value = linger_; return Error::None; }
    const Known o = find(option, v6_);
    const bool stream = type_ == Type::Stream;
    if (stream ? !o.streams : !o.datagrams) return Error::OptionNotSupported;
    if (o.kind == Kind::Flag && (stream ? !o.host_streams : !o.host_datagrams)) { value = (kept_ & bit(option)) != 0; return Error::None; }
#if defined(_WIN32)
    if (option == Option::TypeOfService) { value = type_of_service_; return Error::None; }
#endif
    int number = 0;
    socklen_t size = sizeof number;
    if (::getsockopt(host::Fd(fd_), o.level, o.name, reinterpret_cast<char*>(&number), &size)) return host::last_error();
    if (o.kind == Kind::Flag) number = number != 0;         // BSD answers with the option's bit
#if defined(__linux__)
    if (o.kind == Kind::Size) number /= 2;                  // Linux doubles what it is told, for its own bookkeeping
#endif
    value = number;
    return Error::None;
}

}  // namespace nue::legacy::host_sockets
