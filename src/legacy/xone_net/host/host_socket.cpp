#include "host/platform.hpp"

#include <algorithm>
#include <memory>

namespace nue::legacy::xone::net::host {

int32_t error_from(int e) {
#if defined(_WIN32)
    return e;
#else
    static constexpr struct { int host; int32_t error; } kErrors[] = {
        {EINTR, kInterrupted}, {EBADF, kNotSocket}, {EACCES, kAccess}, {EPERM, kAccess}, {EFAULT, kFault}, {EINVAL, kInvalid}, {EMFILE, kTooMany}, {ENFILE, kTooMany}, {EAGAIN, kWouldBlock},
        {EINPROGRESS, kWouldBlock}, {EALREADY, kAlready}, {ENOTSOCK, kNotSocket}, {EDESTADDRREQ, kNeedsDestination}, {EMSGSIZE, kMessageSize}, {EPROTOTYPE, kWrongProtocol},
        {ENOPROTOOPT, kNoOption}, {EPROTONOSUPPORT, kNoProtocol}, {ESOCKTNOSUPPORT, kNoSocketType}, {EOPNOTSUPP, kNotSupported}, {EAFNOSUPPORT, kNoFamily}, {EADDRINUSE, kAddressInUse},
        {EADDRNOTAVAIL, kAddressNotAvailable}, {ENETDOWN, kNetworkDown}, {ENETUNREACH, kNetworkUnreachable}, {ENETRESET, kNetworkReset}, {ECONNABORTED, kConnectionAborted},
        {ECONNRESET, kConnectionReset}, {EPIPE, kConnectionAborted}, {ENOBUFS, kNoBuffers}, {ENOMEM, kNoBuffers}, {EISCONN, kIsConnected}, {ENOTCONN, kNotConnected}, {ETIMEDOUT, kTimedOut},
        {ECONNREFUSED, kRefused}, {EHOSTDOWN, kHostDown}, {EHOSTUNREACH, kHostUnreachable}};
    if (!e) return kOk;
    if (e == EWOULDBLOCK) return kWouldBlock;
    for (const auto& x : kErrors) if (x.host == e) return x.error;
    return kInvalid;
#endif
}
int32_t last_error() {
#if defined(_WIN32)
    return ::WSAGetLastError();
#else
    return error_from(errno);
#endif
}

NativeAddress to_native(const Address& a) {
    NativeAddress n;
    if (a.family == kInet6) {
        auto& s = reinterpret_cast<sockaddr_in6&>(n.storage);
        s.sin6_family = AF_INET6;
        s.sin6_port = a.port;
        s.sin6_flowinfo = a.flow;
        std::memcpy(&s.sin6_addr, a.v6, 16);
        s.sin6_scope_id = a.scope;
        n.size = sizeof s;
    } else {
        auto& s = reinterpret_cast<sockaddr_in&>(n.storage);
        s.sin_family = AF_INET;
        s.sin_port = a.port;
        std::memcpy(&s.sin_addr, &a.v4, 4);
        n.size = sizeof s;
    }
    return n;
}
Address from_native(const sockaddr* p) {
    Address a;
    if (p->sa_family == AF_INET6) {
        const auto& s = *reinterpret_cast<const sockaddr_in6*>(p);
        a.family = kInet6;
        a.port = s.sin6_port;
        a.flow = s.sin6_flowinfo;
        std::memcpy(a.v6, &s.sin6_addr, 16);
        a.scope = s.sin6_scope_id;
    } else if (p->sa_family == AF_INET) {
        const auto& s = *reinterpret_cast<const sockaddr_in*>(p);
        a.family = kInet;
        a.port = s.sin_port;
        std::memcpy(&a.v4, &s.sin_addr, 4);
    }
    return a;
}

int32_t start() {
#if defined(_WIN32)
    WSADATA data;
    return ::WSAStartup(MAKEWORD(2, 2), &data);
#else
    return kOk;
#endif
}

static int32_t prepare(Native s) {
#if defined(_WIN32)
    u_long yes = 1;
    return ::ioctlsocket(s, FIONBIO, &yes) ? last_error() : kOk;
#else
    ::fcntl(s, F_SETFD, FD_CLOEXEC);
#if defined(SO_NOSIGPIPE)
    int yes = 1;
    ::setsockopt(s, SOL_SOCKET, SO_NOSIGPIPE, &yes, sizeof yes);
#endif
    return ::fcntl(s, F_SETFL, ::fcntl(s, F_GETFL) | O_NONBLOCK) ? last_error() : kOk;
#endif
}

int32_t open(int32_t family, int32_t type, int32_t protocol, Fd& out) {
    const Native s = ::socket(family == kInet6 ? AF_INET6 : AF_INET, type == kStream ? SOCK_STREAM : SOCK_DGRAM, protocol);
    if (Fd(s) == kNone) return last_error();
#if !defined(_WIN32)
    int yes = 1;
    if (family == kInet6) ::setsockopt(s, IPPROTO_IPV6, IPV6_V6ONLY, &yes, sizeof yes);     // as Windows leaves it
    if (type == kStream) ::setsockopt(s, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof yes);       // Windows lets a port be used again while old connections of it wait to die
#endif
    if (const int32_t e = prepare(s)) { close(Fd(s)); return e; }
    out = Fd(s);
    return kOk;
}
void close(Fd fd) {
#if defined(_WIN32)
    ::closesocket(Native(fd));
#else
    ::close(Native(fd));
#endif
}

int32_t bind(Fd fd, const Address& a) { auto n = to_native(a); return ::bind(Native(fd), n.get(), n.size) ? last_error() : kOk; }
int32_t connect(Fd fd, const Address& a) { auto n = to_native(a); return ::connect(Native(fd), n.get(), n.size) ? last_error() : kOk; }
int32_t listen(Fd fd, int32_t backlog) { return ::listen(Native(fd), backlog) ? last_error() : kOk; }
int32_t accept(Fd fd, Fd& out, Address& from) {
    NativeAddress n;
    n.size = sizeof n.storage;
    const Native s = ::accept(Native(fd), n.get(), &n.size);
    if (Fd(s) == kNone) return last_error();
    if (const int32_t e = prepare(s)) { close(Fd(s)); return e; }
    from = from_native(n.get());
    out = Fd(s);
    return kOk;
}

namespace {
template <class T> class Few {                              // room for the usual one or two buffers without memory of the heap
public:
    explicit Few(uint32_t n) : many_(n > 16 ? new T[n] : nullptr) {}
    T* get() { return many_ ? many_.get() : few_; }
private:
    T few_[16];
    std::unique_ptr<T[]> many_;
};
int flags_to_host(uint32_t f) {
    int r = 0;
    if (f & kOutOfBand) r |= MSG_OOB;
    if (f & kPeek) r |= MSG_PEEK;
    if (f & kDontRoute) r |= MSG_DONTROUTE;
#if defined(MSG_NOSIGNAL)
    r |= MSG_NOSIGNAL;
#endif
    return r;
}
}  // namespace

int32_t send(Fd fd, const Buffer* b, uint32_t count, uint32_t flags, const Address* to, uint32_t& sent) {
    sent = 0;
    NativeAddress n;
    if (to) n = to_native(*to);
#if defined(_WIN32)
    DWORD done = 0;
    if (::WSASendTo(Native(fd), reinterpret_cast<WSABUF*>(const_cast<Buffer*>(b)), count, &done, DWORD(flags_to_host(flags)), to ? n.get() : nullptr, to ? n.size : 0, nullptr, nullptr)) return last_error();
    sent = done;
#else
    Few<iovec> v(count);
    for (uint32_t i = 0; i < count; ++i) v.get()[i] = {b[i].data, b[i].size};
    msghdr m{};
    m.msg_iov = v.get();
    m.msg_iovlen = decltype(m.msg_iovlen)(count);
    if (to) { m.msg_name = &n.storage; m.msg_namelen = n.size; }
    const ssize_t done = ::sendmsg(Native(fd), &m, flags_to_host(flags));
    if (done < 0) return last_error();
    sent = uint32_t(done);
#endif
    return kOk;
}

int32_t receive(Fd fd, const Buffer* b, uint32_t count, uint32_t& flags, Address* from, uint32_t& received) {
    received = 0;
    NativeAddress n;
    n.size = sizeof n.storage;
#if defined(_WIN32)
    DWORD done = 0, f = DWORD(flags_to_host(flags));
    const int r = ::WSARecvFrom(Native(fd), reinterpret_cast<WSABUF*>(const_cast<Buffer*>(b)), count, &done, &f, from ? n.get() : nullptr, from ? &n.size : nullptr, nullptr, nullptr);
    const int32_t e = r ? last_error() : kOk;
    if (e == kMessageSize) for (uint32_t i = 0; i < count; ++i) received += b[i].size; else received = done;
    flags = f & (MSG_OOB | MSG_PARTIAL);
    if (e && e != kMessageSize) return e;
    if (from) *from = n.size ? from_native(n.get()) : Address();
    return e;
#else
    Few<iovec> v(count);
    for (uint32_t i = 0; i < count; ++i) v.get()[i] = {b[i].data, b[i].size};
    msghdr m{};
    m.msg_iov = v.get();
    m.msg_iovlen = decltype(m.msg_iovlen)(count);
    if (from) { m.msg_name = &n.storage; m.msg_namelen = n.size; }
    const ssize_t done = ::recvmsg(Native(fd), &m, flags_to_host(flags));
    if (done < 0) return last_error();
    received = uint32_t(done);
    flags = m.msg_flags & MSG_OOB ? kOutOfBand : 0;
    if (from) *from = m.msg_namelen ? from_native(n.get()) : Address();
    if (m.msg_flags & MSG_TRUNC) { flags |= kPartial; return kMessageSize; }
    return kOk;
#endif
}

int32_t shut_down(Fd fd, int32_t how) { return ::shutdown(Native(fd), how) ? last_error() : kOk; }       // SD_RECEIVE, SD_SEND, SD_BOTH are the 0, 1, 2 of everybody
static int32_t name(Fd fd, Address& out, decltype(&::getsockname) f) {
    NativeAddress n;
    n.size = sizeof n.storage;
    if (f(Native(fd), n.get(), &n.size)) return last_error();
    out = from_native(n.get());
    return kOk;
}
int32_t local_name(Fd fd, Address& out) { return name(fd, out, &::getsockname); }
int32_t peer_name(Fd fd, Address& out) { return name(fd, out, &::getpeername); }

static int32_t control(Fd fd, unsigned long what, uint32_t& out) {
#if defined(_WIN32)
    u_long v = 0;
    if (::ioctlsocket(Native(fd), long(what), &v)) return last_error();
#else
    int v = 0;
    if (::ioctl(Native(fd), what, &v)) return last_error();
#endif
    out = uint32_t(v);
    return kOk;
}
int32_t available(Fd fd, uint32_t& bytes) { return control(fd, FIONREAD, bytes); }
int32_t at_mark(Fd fd, uint32_t& yes) { return control(fd, SIOCATMARK, yes); }
int32_t take_error(Fd fd) {
    int e = 0;
    socklen_t size = sizeof e;
    if (::getsockopt(Native(fd), SOL_SOCKET, SO_ERROR, reinterpret_cast<char*>(&e), &size)) return last_error();
    return error_from(e);
}

void poll(Poll* entries, size_t count, int64_t milliseconds) {
#if defined(_WIN32)
    using Entry = WSAPOLLFD;
#else
    using Entry = pollfd;
#endif
    static thread_local std::vector<Entry> list;
    list.resize(count);
    for (size_t i = 0; i < count; ++i) {
        list[i] = {};
        list[i].fd = Native(entries[i].fd);
        const uint32_t w = entries[i].wanted;
        list[i].events = short((w & kRead ? POLLRDNORM : 0) | (w & kWrite ? POLLOUT : 0) | (w & kUrgent ? POLLRDBAND : 0));
    }
    const int wait = int(std::min<int64_t>(milliseconds, 0x7FFFFFFF));
#if defined(_WIN32)
    if (!count) { if (wait) ::Sleep(wait < 0 ? 1 : DWORD(wait)); return; }
    const int n = ::WSAPoll(list.data(), ULONG(count), wait);
#else
    const int n = ::poll(list.data(), nfds_t(count), wait);
#endif
    for (size_t i = 0; i < count; ++i) {
        const short r = n > 0 ? list[i].revents : short(0);
        entries[i].ready = (r & (POLLRDNORM | POLLHUP) ? kRead : 0) | (r & POLLOUT ? kWrite : 0) | (r & (POLLRDBAND | POLLPRI) ? kUrgent : 0) | (r & (POLLERR | POLLNVAL) ? kFailed : 0);
    }
}

}  // namespace nue::legacy::xone::net::host
