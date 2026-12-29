// An ICMP echo: is somebody at that address, and how long does the answer take? Consoles ask their router or a server that way, and the Wii's games have calls for it.
#pragma once
#include "nue_legacy/host_sockets/socket.hpp"

#include <memory>

namespace nue::legacy::host_sockets {

struct Echo { Error error = Error::None; Address from; uint32_t milliseconds = 0; std::vector<uint8_t> data; /* what came back: the same that was sent */ };
class Ping {                                         // one question. Destroying it forgets the answer, without waiting for it
public:
    virtual ~Ping() = default;
    virtual bool done() const = 0;
    virtual const Echo& result() const = 0;          // once done()
    virtual bool wait(uint32_t milliseconds) = 0;    // true: done
};
// IPv4 only, as on the consoles. This machine answers at once and without a packet; for the others: TimedOut after `milliseconds`, HostUnreachable when a router says so,
// NetworkUnreachable beyond `reach`, Access for groups and the broadcast address, and where the system lets no program ask (Linux: net.ipv4.ping_group_range).
std::unique_ptr<Ping> ping(const Address& to, std::span<const uint8_t> data, uint32_t milliseconds, Reach reach, uint8_t hops = 64);

}  // namespace nue::legacy::host_sockets
