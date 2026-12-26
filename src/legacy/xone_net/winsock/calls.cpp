// One function per call of a socket: the guest's arguments checked and taken to socket/socket.hpp.
#include "winsock/api.hpp"

namespace nue::legacy::xone::net {
namespace {
constexpr uint32_t kNonBlocking = 0x8004667E, kBytesToRead = 0x4004667F, kAtMark = 0x40047307;       // FIONBIO, FIONREAD, SIOCATMARK

int32_t check_kind(int32_t& family, int32_t& type, int32_t& protocol) {
    if (!family) { if (!protocol) return kInvalid; family = kInet; }
    if (type && type != kStream && type != kDatagram) return kNoSocketType;
    if (family != kInet && family != kInet6) return kNoFamily;
    if (!type) type = protocol == kUdp ? int32_t(kDatagram) : int32_t(kStream);
    if (!protocol) protocol = type == kStream ? int32_t(kTcp) : int32_t(kUdp);
    return protocol == (type == kStream ? int32_t(kTcp) : int32_t(kUdp)) ? int32_t(kOk) : int32_t(kNoProtocol);
}
}  // namespace

uint64_t socket(int32_t family, int32_t type, int32_t protocol) {
    if (!ready()) return ~0ull;
    Ref<Socket> s;
    int32_t e = check_kind(family, type, protocol);
    if (!e) e = open_socket(family, type, protocol, s);
    if (e) { result(e); return ~0ull; }
    return open_handle_for(std::move(s));
}
uint64_t WSASocketW(int32_t family, int32_t type, int32_t protocol, void*, uint32_t, uint32_t) { return socket(family, type, protocol); }       // every socket can do overlapped operations
int32_t closesocket(uint64_t h) {
    if (!socket_of(h)) return -1;
    kernel::close_handle(h);
    return 0;
}

int32_t bind(uint64_t h, const void* address, int32_t size) {
    const auto s = socket_of(h);
    if (!s) return -1;
    Address a;
    const int32_t e = read_address(address, size, s->family, a);
    return result(e ? e : s->bind(a));
}
int32_t connect(uint64_t h, const void* address, int32_t size) {
    const auto s = socket_of(h);
    if (!s) return -1;
    Address a;
    const int32_t e = read_address(address, size, s->family, a);
    return result(e ? e : s->connect(a));
}
int32_t listen(uint64_t h, int32_t backlog) { const auto s = socket_of(h); return s ? result(s->listen(backlog)) : -1; }
uint64_t accept(uint64_t h, void* address, int32_t* size) {
    const auto s = socket_of(h);
    if (!s) return ~0ull;
    Ref<Socket> made;
    Address from;
    if (const int32_t e = s->accept(made, from)) { result(e); return ~0ull; }
    if (address && size) write_address(from, address, size);
    return open_handle_for(std::move(made));
}
int32_t shutdown(uint64_t h, int32_t how) { const auto s = socket_of(h); return s ? result(s->shut_down(how)) : -1; }

static int32_t send_to(uint64_t h, const char* data, int32_t size, int32_t flags, const Address* to) {
    const auto s = socket_of(h);
    if (!s) return -1;
    if (size < 0) return result(kFault);
    const Buffer b{uint32_t(size), const_cast<char*>(data)};
    uint32_t sent = 0;
    const int32_t e = s->send(&b, 1, uint32_t(flags), to, sent);
    return e ? result(e) : int32_t(sent);
}
int32_t send(uint64_t h, const char* data, int32_t size, int32_t flags) { return send_to(h, data, size, flags, nullptr); }
int32_t sendto(uint64_t h, const char* data, int32_t size, int32_t flags, const void* to, int32_t to_size) {
    if (!to) return send_to(h, data, size, flags, nullptr);
    const auto s = socket_of(h);
    if (!s) return -1;
    Address a;
    if (s->type == kStream) return send_to(h, data, size, flags, nullptr);              // the address is not looked at
    if (const int32_t e = read_address(to, to_size, s->family, a)) return result(e);
    return send_to(h, data, size, flags, &a);
}
static int32_t receive_from(uint64_t h, char* data, int32_t size, int32_t flags, Address* from) {
    const auto s = socket_of(h);
    if (!s) return -1;
    if (size < 0) return result(kFault);
    const Buffer b{uint32_t(size), data};
    uint32_t received = 0, f = uint32_t(flags);
    const int32_t e = s->receive(&b, 1, f, from, received);
    return e ? result(e) : int32_t(received);
}
int32_t recv(uint64_t h, char* data, int32_t size, int32_t flags) { return receive_from(h, data, size, flags, nullptr); }
int32_t recvfrom(uint64_t h, char* data, int32_t size, int32_t flags, void* from, int32_t* from_size) {
    Address a;
    const int32_t n = receive_from(h, data, size, flags, &a);
    if ((n >= 0 || WSAGetLastError() == kMessageSize) && from && from_size && a.family) write_address(a, from, from_size);
    return n;
}

static int32_t give_name(int32_t e, const Address& a, void* address, int32_t* size) {
    if (e) return result(e);
    if (!address || !size || *size < a.size()) return result(kFault);
    write_address(a, address, size);
    return 0;
}
int32_t getsockname(uint64_t h, void* address, int32_t* size) { const auto s = socket_of(h); if (!s) return -1; Address a; const int32_t e = s->local_name(a); return give_name(e, a, address, size); }
int32_t getpeername(uint64_t h, void* address, int32_t* size) { const auto s = socket_of(h); if (!s) return -1; Address a; const int32_t e = s->peer_name(a); return give_name(e, a, address, size); }
int32_t setsockopt(uint64_t h, int32_t level, int32_t name, const void* value, int32_t size) { const auto s = socket_of(h); return s ? result(s->set_option(level, name, value, size)) : -1; }
int32_t getsockopt(uint64_t h, int32_t level, int32_t name, void* value, int32_t* size) {
    const auto s = socket_of(h);
    if (!s) return -1;
    return result(size ? s->get_option(level, name, value, *size) : int32_t(kFault));
}
int32_t ioctlsocket(uint64_t h, uint32_t command, uint32_t* argument) {
    const auto s = socket_of(h);
    if (!s) return -1;
    if (!argument) return result(kFault);
    switch (command) {
    case kNonBlocking: return result(s->set_nonblocking(*argument != 0));
    case kBytesToRead: return result(s->available(*argument));
    case kAtMark: return result(s->at_mark(*argument));
    default: return result(kNotSupported);
    }
}

}  // namespace nue::legacy::xone::net
