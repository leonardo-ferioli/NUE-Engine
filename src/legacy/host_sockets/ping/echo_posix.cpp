// The echo of Linux, Android, macOS and iOS: a datagram socket that speaks ICMP. It may send nothing but echo requests and hears only the answers to its own.
#include "system/platform.hpp"

#if !defined(_WIN32)
#include "ping/echo.hpp"
#include "ping/packet.hpp"

#include <algorithm>
#include <atomic>
#include <chrono>

namespace nue::legacy::host_sockets::host {
namespace {
using Clock = std::chrono::steady_clock;
struct Closing { Fd fd; ~Closing() { close(fd); } };
}  // namespace

Echo echo(const Address& to, const std::vector<uint8_t>& data, uint32_t milliseconds, uint8_t hops) {
    Echo r;
    r.from = to;
    const auto fail = [&](Error e) { r.error = e; return r; };
    const Fd fd = ::socket(AF_INET, SOCK_DGRAM, IPPROTO_ICMP);
    if (fd == -1) return fail(last_error());
    const Closing closing{fd};
    ::fcntl(fd, F_SETFD, FD_CLOEXEC);
    ::fcntl(fd, F_SETFL, ::fcntl(fd, F_GETFL) | O_NONBLOCK);
    const int ttl = hops;
    ::setsockopt(fd, IPPROTO_IP, IP_TTL, &ttl, sizeof ttl);
    auto n = to_native(to);
    if (::connect(fd, n.get(), n.size)) return fail(last_error());

    static std::atomic<uint16_t> count{0};
    const uint16_t number = ++count;
    const std::vector<uint8_t> packet = echo_request(uint16_t(::getpid()), number, data);
    const auto start = Clock::now(), until = start + std::chrono::milliseconds(milliseconds);
    if (::send(fd, packet.data(), packet.size(), 0) < 0) return fail(last_error());

    std::vector<uint8_t> room(packet.size() + 60);          // and the longest header of an IP packet
    for (;;) {
        const auto left = std::chrono::ceil<std::chrono::milliseconds>(until - Clock::now()).count();
        pollfd p{fd, POLLIN, 0};
        const int ready = ::poll(&p, 1, int(std::clamp<int64_t>(left, 0, 0x7FFFFFFF)));
        if (ready < 0 && errno != EINTR) return fail(last_error());
        if (ready <= 0) {
            if (left <= 0) return fail(Error::TimedOut);
            continue;
        }
        const ssize_t got = ::recv(fd, room.data(), room.size(), 0);
        if (got < 0) {
            if (errno == EINTR || errno == EAGAIN || errno == EWOULDBLOCK) continue;
            return fail(last_error());                      // a router's word: nobody there, or too far
        }
        if (!echo_answer({room.data(), size_t(got)}, number, r.data)) continue;
        r.milliseconds = uint32_t(std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - start).count());
        return r;
    }
}

}  // namespace nue::legacy::host_sockets::host
#endif
