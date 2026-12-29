// Sockets as the system makes them, set up the same way everywhere, and addresses in its layout.
#include "system/platform.hpp"

#include <algorithm>
#include <cstring>

namespace nue::legacy::host_sockets::host {

Error start() {
#if defined(_WIN32)
    static const int result = [] { WSADATA data; return ::WSAStartup(MAKEWORD(2, 2), &data); }();       // for the life of the process
    return error_from(result);
#else
    return Error::None;
#endif
}

NativeAddress to_native(const Address& a) {
    NativeAddress n;
    if (a.v6) {
        sockaddr_in6 s{};
        s.sin6_family = AF_INET6;
        s.sin6_port = htons(a.port);
        std::memcpy(&s.sin6_addr, a.bytes.data(), 16);
        s.sin6_scope_id = a.scope;
        std::memcpy(&n.storage, &s, sizeof s);
        n.size = sizeof s;
    } else {
        sockaddr_in s{};
        s.sin_family = AF_INET;
        s.sin_port = htons(a.port);
        std::memcpy(&s.sin_addr, a.bytes.data(), 4);
        std::memcpy(&n.storage, &s, sizeof s);
        n.size = sizeof s;
    }
    return n;
}
Address from_native(const sockaddr* p) {
    Address a;
    if (p->sa_family == AF_INET6) {
        sockaddr_in6 s;
        std::memcpy(&s, p, sizeof s);
        a.v6 = true;
        a.port = ntohs(s.sin6_port);
        std::memcpy(a.bytes.data(), &s.sin6_addr, 16);
        a.scope = s.sin6_scope_id;
    } else if (p->sa_family == AF_INET) {
        sockaddr_in s;
        std::memcpy(&s, p, sizeof s);
        a.port = ntohs(s.sin_port);
        std::memcpy(a.bytes.data(), &s.sin_addr, 4);
    }
    return a;
}

bool fit(const Address& address, bool v6, Address& out) {
    if (address.v6 == v6) { out = address; return true; }
    if (!v6) { out = address.unmapped(); return !out.v6; }
    out = {};
    out.v6 = true;
    out.port = address.port;
    if (address.is_any()) return true;                      // of both families, and not only of the one inside
    out.bytes[10] = out.bytes[11] = 0xFF;
    std::copy_n(address.bytes.begin(), 4, out.bytes.begin() + 12);
    return true;
}
Address this_machine(const Address& like) {
    Address a = like;
    a.scope = 0;
    if (!like.v6 || like.is_mapped()) {
        const size_t at = like.v6 ? 12 : 0;
        a.bytes[at] = 127;
        a.bytes[at + 1] = a.bytes[at + 2] = 0;
        a.bytes[at + 3] = 1;
    } else {
        a.bytes = {};
        a.bytes[15] = 1;
    }
    return a;
}

#if !defined(__linux__)
static Error prepare(Fd fd) {
#if defined(_WIN32)
    ::SetHandleInformation(reinterpret_cast<HANDLE>(fd), HANDLE_FLAG_INHERIT, 0);
    u_long yes = 1;
    return ::ioctlsocket(fd, long(FIONBIO), &yes) ? last_error() : Error::None;
#else
    int yes = 1;
#if defined(SO_NOSIGPIPE)
    ::setsockopt(fd, SOL_SOCKET, SO_NOSIGPIPE, &yes, sizeof yes);
#endif
    static_cast<void>(yes);
    ::fcntl(fd, F_SETFD, FD_CLOEXEC);
    return ::fcntl(fd, F_SETFL, ::fcntl(fd, F_GETFL) | O_NONBLOCK) ? last_error() : Error::None;
#endif
}
#endif

static bool valid(Fd fd) { return intptr_t(fd) != -1; }

Error open(Type type, bool v6, Fd& out) {
    const int family = v6 ? AF_INET6 : AF_INET, kind = type == Type::Stream ? SOCK_STREAM : SOCK_DGRAM;
#if defined(_WIN32)
    const Fd fd = ::WSASocketW(family, kind, 0, nullptr, 0, WSA_FLAG_OVERLAPPED | WSA_FLAG_NO_HANDLE_INHERIT);
#elif defined(__linux__)
    const Fd fd = ::socket(family, kind | SOCK_NONBLOCK | SOCK_CLOEXEC, 0);
#else
    const Fd fd = ::socket(family, kind, 0);
#endif
    if (!valid(fd)) return last_error();
#if !defined(__linux__)
    if (const Error e = prepare(fd); e != Error::None) { close(fd); return e; }
#endif
    if (v6) {                                               // Windows starts with IPv6 alone, the others with both
        const int no = 0;
        ::setsockopt(fd, IPPROTO_IPV6, IPV6_V6ONLY, reinterpret_cast<const char*>(&no), sizeof no);
    }
    if (type == Type::Datagram) report_refusals(fd, false);
    out = fd;
    return Error::None;
}

Error accept(Fd listener, Fd& out, NativeAddress& from) {
    from.size = sizeof from.storage;
#if defined(__linux__)
    const Fd fd = ::accept4(listener, from.get(), &from.size, SOCK_NONBLOCK | SOCK_CLOEXEC);
    if (!valid(fd)) return last_error();
#else
    const Fd fd = ::accept(listener, from.get(), &from.size);
    if (!valid(fd)) return last_error();
    if (const Error e = prepare(fd); e != Error::None) { close(fd); return e; }
#endif
    out = fd;
    return Error::None;
}

void close(Fd fd) {
#if defined(_WIN32)
    ::closesocket(fd);
#else
    ::close(fd);
#endif
}

int pending_error(Fd fd) {
    int e = 0;
    socklen_t size = sizeof e;
    ::getsockopt(fd, SOL_SOCKET, SO_ERROR, reinterpret_cast<char*>(&e), &size);
    return e;
}

}  // namespace nue::legacy::host_sockets::host
