// The calls of a socket, and what happens when the host says it is ready.
#include "socket/socket.hpp"
#include "socket/reactor.hpp"

#include <algorithm>

namespace nue::legacy::xone::net {

int32_t open_socket(int32_t family, int32_t type, int32_t protocol, Ref<Socket>& out) {
    host::Fd fd;
    if (const int32_t e = host::open(family, type, protocol, fd)) return e;
    out = Ref<Socket>::adopt(new Socket(family, type, protocol, fd));
    return kOk;
}
Socket::~Socket() { if (fd_ != host::kNone) host::close(fd_); }

void Socket::closed() {
    std::lock_guard lock(mutex_);
    while (!receives_.empty()) { const auto op = std::move(receives_.front()); receives_.pop_front(); finish(*op, kAborted); }
    while (!sends_.empty()) { const auto op = std::move(sends_.front()); sends_.pop_front(); finish(*op, kAborted); }
    selection_ = {};
    connecting_ = false;
    host::close(std::exchange(fd_, host::kNone));
    for (Waiter* w : waiters_) kernel::set_event(*w->event);
    waiters_.clear();
    watch(*this, host::kNone, 0);
}

// ---------------------------------------------------------------------------------------------------- waiting
uint32_t Socket::poll_now(uint32_t wanted) {
    host::Poll p{fd_, wanted, 0};
    host::poll(&p, 1, 0);
    return p.ready;
}
void Socket::refresh() {
    if (fd_ == host::kNone) return;
    uint32_t wanted = connecting_ ? host::kWrite : wanted_events();
    if (!connecting_) {
        if (!receives_.empty()) wanted |= host::kRead;
        if (!sends_.empty()) wanted |= host::kWrite;
    }
    for (const Waiter* w : waiters_) wanted |= w->wanted;
    watch(*this, fd_, wanted);
}
void Socket::add_waiter(Waiter& w) {
    std::lock_guard lock(mutex_);
    if (fd_ == host::kNone) { kernel::set_event(*w.event); return; }
    if (type == kStream && !connected_ && !connecting_ && !listening_) return;          // nothing will happen to it; some hosts call that "hung up"
    waiters_.push_back(&w);
    refresh();
}
void Socket::remove_waiter(Waiter& w) {
    std::lock_guard lock(mutex_);
    std::erase(waiters_, &w);
    refresh();
}

// A call of the guest that may wait: `attempt` runs with the lock, as often as the host says it is worth it.
template <class Attempt> int32_t Socket::until_done(uint32_t wanted, int32_t timeout, Attempt attempt) {
    const auto deadline = Clock::now() + std::chrono::milliseconds(timeout);
    for (;;) {
        kernel::Event event(true, false);
        Waiter w{wanted, &event};
        {
            std::lock_guard lock(mutex_);
            if (fd_ == host::kNone) return kInterrupted;
            const int32_t e = attempt();
            if (e != kWouldBlock || nonblocking_) return e;
            waiters_.push_back(&w);
            refresh();
        }
        uint32_t ms = kernel::kInfinite;
        if (timeout > 0) ms = uint32_t(std::max<int64_t>(0, std::chrono::ceil<std::chrono::milliseconds>(deadline - Clock::now()).count()));
        kernel::Waitable* const one[] = {&event};
        const uint32_t r = kernel::wait(one, 1, false, ms);
        remove_waiter(w);
        if (r == kernel::kWaitTimeout) return kTimedOut;
    }
}

void Socket::on_ready(uint32_t what) {
    std::lock_guard lock(mutex_);
    if (fd_ == host::kNone) return;
    if (connecting_) { if (what & (host::kWrite | host::kFailed)) settle_connect(); }
    else {
        while (!receives_.empty()) {
            const int32_t e = attempt_receive(*receives_.front());
            if (e == kWouldBlock) break;
            const auto op = std::move(receives_.front());
            receives_.pop_front();
            finish(*op, e);
        }
        while (!sends_.empty()) {
            const int32_t e = attempt_send(*sends_.front());
            if (e == kWouldBlock) break;
            const auto op = std::move(sends_.front());
            sends_.pop_front();
            finish(*op, e);
        }
        look_for_events(what);
    }
    std::erase_if(waiters_, [&](Waiter* w) { if (!(what & (w->wanted | host::kFailed))) return false; kernel::set_event(*w->event); return true; });
    refresh();
}

uint32_t Socket::is_ready(uint32_t wanted) {
    std::lock_guard lock(mutex_);
    if (fd_ == host::kNone) return host::kFailed;
    if (connecting_) {
        const uint32_t r = poll_now(host::kWrite);
        if (!r) return 0;
        settle_connect();
        refresh();
    }
    if (connect_error_) return host::kFailed;
    if (type == kStream && !connected_ && !listening_) return 0;
    if (type == kDatagram && !bound_) wanted &= ~uint32_t(host::kRead);
    const uint32_t r = wanted ? poll_now(wanted) : 0;
    return (r & host::kFailed ? r | host::kRead | host::kWrite : r) & wanted;
}

// ---------------------------------------------------------------------------------------------------- addresses
// Where an address of the guest is for the host. A title that stays in this machine is on its loopback network, whatever address it asked for.
int32_t Socket::route(Address& a) const {
    if (!reachable(a, network().reach)) return kNetworkUnreachable;
    if (a.is_any()) { const uint16_t port = a.port; a = Address::loopback(a.family); a.port = port; }
    if (family == kInet6 && !only_v6_ && network().reach == Reach::Machine && !a.is_mapped()) {        // a socket of both kinds is bound to ::ffff:127.0.0.1
        const uint16_t port = a.port;
        a = Address::any(kInet6);
        a.port = port;
        a.v6[10] = a.v6[11] = 0xFF;
        a.v6[12] = 127;
        a.v6[15] = 1;
    }
    return kOk;
}
int32_t Socket::bind(const Address& wanted) {
    std::lock_guard lock(mutex_);
    if (fd_ == host::kNone) return kNotSocket;
    if (bound_) return kInvalid;
    Address a = wanted;
    const bool any = a.is_any();
    if (network().reach == Reach::Machine) { if (route(a)) return kAddressNotAvailable; }
    const int32_t e = host::bind(fd_, a);
    if (!e) { bound_ = true; any_ = any; }
    return e;
}
int32_t Socket::bind_first() {                              // what sendto and connect do for a socket without a port
    if (bound_) return kOk;
    if (type == kDatagram && network().reach == Reach::Machine) {
        Address a = Address::any(family);
        if (const int32_t e = route(a)) return e;
        if (const int32_t e = host::bind(fd_, a)) return e;
        any_ = true;
    }
    bound_ = true;
    return kOk;
}
int32_t Socket::local_name(Address& out) {
    std::lock_guard lock(mutex_);
    if (fd_ == host::kNone) return kNotSocket;
    if (!bound_) return kInvalid;
    const int32_t e = host::local_name(fd_, out);
    if (!e && any_ && !connected_) { const uint16_t port = out.port; out = Address::any(family); out.port = port; }
    return e;
}
int32_t Socket::peer_name(Address& out) {
    std::lock_guard lock(mutex_);
    if (fd_ == host::kNone) return kNotSocket;
    return connected_ ? host::peer_name(fd_, out) : int32_t(kNotConnected);
}

// ---------------------------------------------------------------------------------------------------- connections
void Socket::settle_connect() {
    connecting_ = false;
    connect_error_ = host::take_error(fd_);
    if (!connect_error_) { Address peer; if (host::peer_name(fd_, peer)) connect_error_ = kRefused; }
    connected_ = !connect_error_;
    error_ = connect_error_;
    tell(kEventConnect, connect_error_);
    if (connected_) tell(kEventWrite, 0);
}
int32_t Socket::connect(const Address& to) {
    bool started = false;
    return until_done(host::kWrite, 0, [&]() -> int32_t {
        if (started) { if (connecting_) return kWouldBlock; return std::exchange(connect_error_, 0); }
        if (connecting_) return kAlready;
        if (listening_) return kInvalid;
        if (type == kStream && connected_) return kIsConnected;
        Address a = to;
        if (type == kDatagram && a.is_any() && a.port == 0) { host::connect(fd_, a); connected_ = false; return kOk; }         // forgets the peer
        if (!a.port) return kAddressNotAvailable;
        if (const int32_t e = route(a)) return e;
        if (const int32_t e = bind_first()) return e;
        connect_error_ = 0;
        const int32_t e = host::connect(fd_, a);
        if (!e) { connected_ = true; tell(kEventConnect, 0); tell(kEventWrite, 0); return kOk; }
        if (e != kWouldBlock) return e;
        connecting_ = started = true;
        refresh();
        return kWouldBlock;
    });
}
int32_t Socket::listen(int32_t backlog) {
    std::lock_guard lock(mutex_);
    if (fd_ == host::kNone) return kNotSocket;
    if (type != kStream) return kNotSupported;
    if (connected_) return kIsConnected;
    if (!bound_) return kInvalid;
    const int32_t e = host::listen(fd_, backlog);
    if (!e) { listening_ = true; refresh(); }
    return e;
}
int32_t Socket::accept(Ref<Socket>& out, Address& from) {
    return until_done(host::kRead, 0, [&]() -> int32_t {
        if (type != kStream) return kNotSupported;
        if (!listening_) return kInvalid;
        host::Fd fd;
        const int32_t e = host::accept(fd_, fd, from);
        allow(kEventAccept);
        refresh();
        if (e) return e;
        out = Ref<Socket>::adopt(new Socket(family, type, protocol, fd));       // with the properties of this one
        out->bound_ = out->connected_ = true;
        out->nonblocking_ = nonblocking_;
        if (selection_.selected) out->select_events(selection_.event, selection_.selected);
        return kOk;
    });
}
int32_t Socket::shut_down(int32_t how) {
    std::lock_guard lock(mutex_);
    if (fd_ == host::kNone) return kNotSocket;
    if (type == kStream && !connected_) return kNotConnected;
    if (how < 0 || how > 2) return kInvalid;
    if (type == kStream) if (const int32_t e = host::shut_down(fd_, how)) return e;
    if (how != 1) receive_shut_ = true;
    if (how != 0) send_shut_ = true;
    return kOk;
}

// ---------------------------------------------------------------------------------------------------- data
int32_t Socket::may_send(const Address* to) {
    if (send_shut_) return kShutDown;
    return connected_ || (type == kDatagram && to) ? int32_t(kOk) : int32_t(kNotConnected);
}
int32_t Socket::may_receive() const {
    if (receive_shut_) return kShutDown;
    if (type == kStream) return connected_ ? int32_t(kOk) : int32_t(kNotConnected);
    return bound_ ? int32_t(kOk) : int32_t(kInvalid);
}
int32_t Socket::send_now(const host::Buffer* buffers, uint32_t count, uint32_t flags, const Address* to, uint32_t& sent) {
    Address a;
    if (to && type == kDatagram) {
        a = *to;
        if (const int32_t e = route(a)) return e;
        if (const int32_t e = bind_first()) return e;
    }
    const int32_t e = host::send(fd_, buffers, count, flags, to && type == kDatagram ? &a : nullptr, sent);
    if (e == kWouldBlock) { allow(kEventWrite); refresh(); }
    return e;
}
int32_t Socket::receive_now(const host::Buffer* buffers, uint32_t count, uint32_t& flags, Address* from, uint32_t& received) {
    const int32_t e = host::receive(fd_, buffers, count, flags, from, received);
    allow(kEventRead);
    refresh();
    return e;
}

// The buffers from byte `skip` on.
static std::vector<host::Buffer> rest_of(const host::Buffer* b, uint32_t count, uint32_t skip) {
    std::vector<host::Buffer> r;
    for (uint32_t i = 0; i < count; ++i) {
        if (skip >= b[i].size) { skip -= b[i].size; continue; }
        r.push_back({b[i].size - skip, b[i].data + skip});
        skip = 0;
    }
    return r;
}
static uint64_t total(const host::Buffer* b, uint32_t count) { uint64_t n = 0; for (uint32_t i = 0; i < count; ++i) n += b[i].size; return n; }

int32_t Socket::send(const host::Buffer* buffers, uint32_t count, uint32_t flags, const Address* to, uint32_t& sent) {
    sent = 0;
    const uint64_t all = total(buffers, count);
    const int32_t e = until_done(host::kWrite, send_timeout_, [&]() -> int32_t {        // a blocking socket sends everything
        if (const int32_t refused = may_send(to)) return refused;
        if (!sends_.empty()) return kWouldBlock;
        for (;;) {
            uint32_t n = 0;
            const auto rest = sent ? rest_of(buffers, count, sent) : std::vector<host::Buffer>();
            if (const int32_t error = send_now(sent ? rest.data() : buffers, sent ? uint32_t(rest.size()) : count, flags, to, n)) return error;
            sent += n;
            if (type != kStream || nonblocking_ || sent >= all) return kOk;
        }
    });
    return e == kWouldBlock && sent ? int32_t(kOk) : e;
}
int32_t Socket::receive(const host::Buffer* buffers, uint32_t count, uint32_t& flags, Address* from, uint32_t& received) {
    received = 0;
    const uint32_t asked = flags;
    const bool whole = asked & kWaitAll && type == kStream && !(asked & kPeek);
    const uint64_t all = total(buffers, count);
    return until_done(host::kRead, receive_timeout_, [&]() -> int32_t {
        if (const int32_t refused = may_receive()) return refused;
        if (!receives_.empty()) return kWouldBlock;
        for (;;) {
            uint32_t n = 0;
            flags = asked & ~uint32_t(kWaitAll);
            const auto rest = received ? rest_of(buffers, count, received) : std::vector<host::Buffer>();
            const int32_t e = receive_now(received ? rest.data() : buffers, received ? uint32_t(rest.size()) : count, flags, from, n);
            received += n;
            if (e || !whole || !n || received >= all) return e;
        }
    });
}

int32_t Socket::set_nonblocking(bool on) {
    std::lock_guard lock(mutex_);
    if (!on && selection_.selected) return kInvalid;
    nonblocking_ = on;
    return kOk;
}
int32_t Socket::available(uint32_t& bytes) {
    std::lock_guard lock(mutex_);
    bytes = 0;
    return type == kStream && !connected_ ? int32_t(kOk) : host::available(fd_, bytes);
}
int32_t Socket::at_mark(uint32_t& yes) { std::lock_guard lock(mutex_); return host::at_mark(fd_, yes); }

}  // namespace nue::legacy::xone::net
