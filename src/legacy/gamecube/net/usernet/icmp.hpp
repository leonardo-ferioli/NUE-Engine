// Echoes ("is somebody there?") and the news that a packet cannot be delivered.
#pragma once
#include "nue_legacy/host_sockets/ping.hpp"
#include "usernet/link.hpp"

#include <list>
#include <memory>

namespace nue::legacy::gamecube::usernet {

enum Unreachable : uint8_t { kNet = 0, kHost = 1, kPort = 3 };
void send_unreachable(Link& link, Unreachable what, uint32_t from, View header, View data);          // the packet it is about comes back, or enough of it

class Icmp {
public:
    explicit Icmp(Link& link) : link_(link) {}
    void from_guest(const Packet& packet);
    void pump();
    void reset() { asked_.clear(); }
private:
    struct Asked { uint32_t to = 0; Bytes header, message; std::unique_ptr<host_sockets::Ping> ping; };
    void answer(const Asked& asked);

    Link& link_;
    std::list<Asked> asked_;
};

}  // namespace nue::legacy::gamecube::usernet
