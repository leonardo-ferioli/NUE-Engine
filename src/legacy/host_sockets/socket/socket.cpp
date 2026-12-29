// A socket's life: from open() to close(), with a word about where it stands, because the systems answer a call at the wrong time in different ways.
#include "system/platform.hpp"

#include <utility>

namespace nue::legacy::host_sockets {
namespace {
// How many who may not talk to us, or who are gone already, one call passes over before it says that nobody is there.
constexpr int kPassedOver = 64;

Error destination(const Address& asked, bool v6, Reach reach, Address& to) {
    if (!host::fit(asked, v6, to)) return Error::FamilyNotSupported;
    if (to.port == 0) return Error::AddressNotAvailable;            // Linux: refused, or an invalid argument
    if (to.is_any()) to = host::this_machine(to);                   // so do Linux and BSD; Windows has no such address
    return reachable(to, reach) ? Error::None : Error::NetworkUnreachable;
}
}  // namespace

void Socket::take(Socket& other) noexcept {
    fd_ = std::exchange(other.fd_, -1);
    type_ = other.type_;
    v6_ = other.v6_;
    reach_ = other.reach_;
    phase_ = other.phase_;
    bound_ = other.bound_;
    type_of_service_ = other.type_of_service_;
    kept_ = other.kept_;
    linger_ = other.linger_;
}
Socket& Socket::operator=(Socket&& other) noexcept {
    if (this != &other) { close(); take(other); }
    return *this;
}

Socket Socket::open(Type type, bool v6, Reach reach, Error* error) {
    Socket s;
    s.type_ = type;
    s.v6_ = v6;
    s.reach_ = reach;
    host::Fd fd{};
    Error e = host::start();
    if (e == Error::None) e = host::open(type, v6, fd);
    if (e == Error::None) s.fd_ = intptr_t(fd);
    if (error) *error = e;
    return s;
}
void Socket::close() {
    if (is_open()) host::close(host::Fd(std::exchange(fd_, -1)));
}

Error Socket::bind(const Address& address) {
    if (!is_open()) return Error::NotSocket;
    Address at;
    if (!host::fit(address, v6_, at)) return Error::FamilyNotSupported;
    if (reach_ == Reach::Machine && !at.is_loopback()) {
        // Programs that look for others bind to "any", to a group or to the broadcast address, and all of them would listen outside. An interface's own address: there is none.
        if (!at.is_any() && !at.is_multicast() && !at.is_broadcast()) return Error::AddressNotAvailable;
        at = host::this_machine(at);
    }
    auto n = host::to_native(at);
    if (::bind(host::Fd(fd_), n.get(), n.size)) return host::last_error();
    bound_ = true;
    return Error::None;
}
// A datagram socket that sends without bind() gets a port on every interface. With Reach::Machine it must not.
Error Socket::bind_for(const Address& destination) {
    if (bound_ || reach_ != Reach::Machine) return Error::None;
    Address own = host::this_machine(destination);
    own.port = 0;
    return bind(own);
}

Error Socket::connect(const Address& address) {
    if (!is_open()) return Error::NotSocket;
    if (type_ == Type::Stream) {
        if (phase_ == Phase::Listening) return Error::NotSupported;
        if (phase_ == Phase::Connecting) {                          // a program may ask by connecting again
            if (const Error e = take_error(); e != Error::None) return e;
            if (phase_ == Phase::Connecting) return Error::Already;
        }
        if (phase_ == Phase::Connected) return Error::IsConnected;
    }
    Address to;
    if (const Error e = destination(address, v6_, reach_, to); e != Error::None) return e;
    const auto fd = host::Fd(fd_);
    if (type_ == Type::Datagram) {
        if (const Error e = bind_for(to); e != Error::None) return e;
        host::report_refusals(fd, true);                            // there is one other side now, and its absence is worth knowing
    } else if (to.is_loopback()) {
        host::refuse_at_once(fd);
    }
    auto n = host::to_native(to);
    int r = ::connect(fd, n.get(), n.size);
    Error e = r ? host::last_error() : Error::None;
    if (e == Error::ConnectionAborted && phase_ == Phase::Failed) {        // Linux says once more that the last attempt failed, and tries at the next call
        r = ::connect(fd, n.get(), n.size);
        e = r ? host::last_error() : Error::None;
    }
    if (e == Error::None) phase_ = Phase::Connected;
    else if (type_ == Type::Stream && (e == Error::WouldBlock || e == Error::InProgress)) { phase_ = Phase::Connecting; e = Error::InProgress; }
    else return e;
    bound_ = true;
    return e;
}

Error Socket::listen(int backlog) {
    if (!is_open()) return Error::NotSocket;
    if (type_ != Type::Stream) return Error::NotSupported;
    if (!bound_) if (const Error e = bind(Address::ipv4(0)); e != Error::None) return e;       // Windows refuses, and the others would listen everywhere
    if (::listen(host::Fd(fd_), backlog < 0 ? SOMAXCONN : backlog ? backlog : 1)) return host::last_error();
    phase_ = Phase::Listening;
    return Error::None;
}

Error Socket::accept(Socket& out, Address& from) {
    if (!is_open()) return Error::NotSocket;
    if (type_ != Type::Stream) return Error::NotSupported;
    for (int i = 0; i < kPassedOver; ++i) {
        host::Fd fd{};
        host::NativeAddress n;
        const Error e = host::accept(host::Fd(fd_), fd, n);
        // Who came and left before anybody asked. Linux gives the new connection's own troubles here as well.
        if (e == Error::ConnectionAborted || e == Error::ConnectionReset || e == Error::NetworkUnreachable || e == Error::HostUnreachable || e == Error::TimedOut) continue;
        if (e != Error::None) return e;
        Socket s;
        s.fd_ = intptr_t(fd);
        const Address who = host::from_native(n.get());
        if (!reachable(who, reach_)) continue;                      // closes it
        s.v6_ = v6_;
        s.reach_ = reach_;
        s.phase_ = Phase::Connected;
        s.bound_ = true;
        s.type_of_service_ = type_of_service_;
        s.kept_ = kept_;
        s.linger_ = linger_;
        out = std::move(s);
        from = who;
        return Error::None;
    }
    return Error::WouldBlock;
}

// Whether a stream is one to send and receive with. While it connects, that is "not yet", as on Linux; Windows and BSD say "not connected" to who sends too early.
Error Socket::talkable() {
    if (type_ != Type::Stream || phase_ == Phase::Connected) return Error::None;
    if (phase_ != Phase::Connecting) return Error::NotConnected;
    if (const Error e = take_error(); e != Error::None) return e;
    return phase_ == Phase::Connected ? Error::None : Error::WouldBlock;
}

Error Socket::send(std::span<const uint8_t> data, uint32_t flags, size_t& sent, const Address* to) {
    sent = 0;
    if (!is_open()) return Error::NotSocket;
    if (const Error e = talkable(); e != Error::None) return e;
    const auto fd = host::Fd(fd_);
    if (type_ == Type::Stream) return host::send(fd, data, flags, sent, nullptr);
    Error e;
    if (to) {
        Address there;
        if (e = destination(*to, v6_, reach_, there); e != Error::None) return e;
        if (e = bind_for(there); e != Error::None) return e;
        auto n = host::to_native(there);
        e = host::send(fd, data, flags, sent, &n);
        bound_ = bound_ || e == Error::None;
    } else {
        if (phase_ != Phase::Connected) return Error::AddressRequired;
        e = host::send(fd, data, flags, sent, nullptr);
    }
    return e == Error::ConnectionReset ? Error::ConnectionRefused : e;       // Windows' word for "nobody has that port"
}

Error Socket::receive(std::span<uint8_t> data, uint32_t flags, size_t& received, Address* from) {
    received = 0;
    if (!is_open()) return Error::NotSocket;
    if (const Error e = talkable(); e != Error::None) return e;
    const auto fd = host::Fd(fd_);
    host::NativeAddress n;
    if (type_ == Type::Stream) {
        if (data.empty()) return Error::None;
        const Error e = host::receive(fd, data, flags, received, n);
        if (from && e == Error::None && peer(*from) != Error::None) *from = {};
        return e == Error::ShutDown ? Error::None : e;              // after shut_down(Receive) nothing comes any more; Windows calls it an error
    }
    for (int i = 0; i < kPassedOver; ++i) {
        const Error e = host::receive(fd, data, flags, received, n);
        if (e == Error::None || e == Error::MessageSize) {
            const Address who = n.size ? host::from_native(n.get()) : Address();
            if (reachable(who, reach_)) {
                if (from) *from = who;
                return e;
            }
            if (flags & kPeek) { size_t dropped; host::receive(fd, {}, 0, dropped, n); }
            received = 0;
            continue;
        }
        if (e == Error::ShutDown) return Error::None;
        if (e != Error::ConnectionReset) return e;
        if (phase_ == Phase::Connected) return Error::ConnectionRefused;
    }
    return Error::WouldBlock;
}

Error Socket::shut_down(Side side) {
    if (!is_open()) return Error::NotSocket;
    if (type_ == Type::Stream && phase_ != Phase::Connected && phase_ != Phase::Connecting) return Error::NotConnected;
#if defined(_WIN32)
    const int how = side == Side::Receive ? SD_RECEIVE : side == Side::Send ? SD_SEND : SD_BOTH;
#else
    const int how = side == Side::Receive ? SHUT_RD : side == Side::Send ? SHUT_WR : SHUT_RDWR;
#endif
    return ::shutdown(host::Fd(fd_), how) ? host::last_error() : Error::None;
}

Error Socket::local(Address& out) const {
    out = {};
    out.v6 = v6_;
    if (!is_open()) return Error::NotSocket;
    host::NativeAddress n;
    if (::getsockname(host::Fd(fd_), n.get(), &n.size)) {
        const Error e = host::last_error();
        return e == Error::Invalid ? Error::None : e;               // no address yet: zeros; Windows calls it an error
    }
    out = host::from_native(n.get());
    return Error::None;
}
Error Socket::peer(Address& out) const {
    if (!is_open()) return Error::NotSocket;
    host::NativeAddress n;
    if (::getpeername(host::Fd(fd_), n.get(), &n.size)) return host::last_error();
    out = host::from_native(n.get());
    return Error::None;
}

size_t Socket::available() const {
    if (!is_open() || (type_ == Type::Stream && phase_ != Phase::Connected && phase_ != Phase::Connecting)) return 0;
    const auto fd = host::Fd(fd_);
    if (type_ == Type::Stream) {
#if defined(_WIN32)
        u_long n = 0;
        return ::ioctlsocket(fd, long(FIONREAD), &n) ? 0 : size_t(n);
#else
        int n = 0;
        return ::ioctl(fd, FIONREAD, &n) || n < 0 ? 0 : size_t(n);
#endif
    }
    // The systems count the first datagram, all of them, or all with their addresses. One look at the first one is the same everywhere.
    static thread_local std::vector<uint8_t> room(65536);
    for (int i = 0; i < kPassedOver; ++i) {
        host::NativeAddress n;
        size_t size = 0;
        const Error e = host::receive(fd, room, kPeek, size, n);
        if (e != Error::None && e != Error::MessageSize) return 0;
        if (!n.size || reachable(host::from_native(n.get()), reach_)) return size;
        host::receive(fd, {}, 0, size, n);
    }
    return 0;
}

Error Socket::take_error() {
    if (!is_open()) return Error::NotSocket;
    Error e = host::error_from(host::pending_error(host::Fd(fd_)));
    if (type_ == Type::Datagram) return e == Error::ConnectionReset ? Error::ConnectionRefused : e;
    if (phase_ == Phase::Failed) return Error::None;                // told already; Windows keeps it and would tell it every time
    if (phase_ == Phase::Connecting) {
        Address other;
        if (e != Error::None) phase_ = Phase::Failed;
        else if (peer(other) == Error::None) phase_ = Phase::Connected;
    }
    return e;
}

}  // namespace nue::legacy::host_sockets
