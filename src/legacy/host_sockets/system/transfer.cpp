// Bytes in and out with the system's own calls. A datagram that does not fit is the reason for recvmsg: only that one says it was cut.
#include "system/platform.hpp"

#include <algorithm>
#if !defined(_WIN32)
#include <sys/uio.h>
#endif

namespace nue::legacy::host_sockets::host {
namespace {
constexpr size_t kMost = 0x40000000;                        // of one call; streams take the rest with the next one
int to_flags(uint32_t flags) {
    int f = 0;
    if (flags & kPeek) f |= MSG_PEEK;
    if (flags & kUrgentData) f |= MSG_OOB;
#if defined(MSG_NOSIGNAL)
    f |= MSG_NOSIGNAL;
#endif
    return f;
}
}  // namespace

Error receive(Fd fd, std::span<uint8_t> data, uint32_t flags, size_t& received, NativeAddress& from) {
    received = 0;
    uint8_t nothing;
    void* const to = data.empty() ? &nothing : data.data();
    const size_t size = std::min(data.size(), kMost);
    from.size = sizeof from.storage;
#if defined(_WIN32)
    const int n = ::recvfrom(fd, static_cast<char*>(to), int(size), to_flags(flags), from.get(), &from.size);
    if (n < 0) {
        const Error e = last_error();
        if (e == Error::MessageSize) received = size;
        else from.size = 0;
        return e;
    }
    received = size_t(n);
    return Error::None;
#else
    iovec v{to, size};
    msghdr m{};
    m.msg_iov = &v;
    m.msg_iovlen = 1;
    ssize_t n;
    do {
        m.msg_name = &from.storage;
        m.msg_namelen = from.size;
        n = ::recvmsg(fd, &m, to_flags(flags));
    } while (n < 0 && errno == EINTR);
    from.size = n < 0 ? 0 : m.msg_namelen;
    if (n < 0) return last_error();
    received = size_t(n);
    return m.msg_flags & MSG_TRUNC ? Error::MessageSize : Error::None;
#endif
}

Error send(Fd fd, std::span<const uint8_t> data, uint32_t flags, size_t& sent, NativeAddress* to) {
    sent = 0;
    const uint8_t nothing = 0;
    const void* const from = data.empty() ? &nothing : data.data();
    const size_t size = std::min(data.size(), kMost);
    sockaddr* const name = to ? to->get() : nullptr;
    const socklen_t name_size = to ? to->size : 0;
#if defined(_WIN32)
    const int n = ::sendto(fd, static_cast<const char*>(from), int(size), to_flags(flags & kUrgentData), name, name_size);
#else
    ssize_t n;
    do n = ::sendto(fd, from, size, to_flags(flags & kUrgentData), name, name_size); while (n < 0 && errno == EINTR);
#endif
    if (n < 0) return last_error();
    sent = size_t(n);
    return Error::None;
}

}  // namespace nue::legacy::host_sockets::host
