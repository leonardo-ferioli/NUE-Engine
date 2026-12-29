// The guest's UDP ports, each with a socket of the host. What arrives at the socket arrives at the port, whoever sent it.
#pragma once
#include "usernet/datagram.hpp"

#include <list>

namespace nue::legacy::gamecube::usernet {

class Udp {
public:
    explicit Udp(Link& link);
    void listen(uint16_t port);                              // before the guest has sent anything from it, and until the end
    void from_guest(const Packet& packet, const Datagram& datagram);
    void group(uint32_t address, bool in);                   // the guest listens to a multicast group, or no longer
    void pump();
    void reset();                                            // the ports of listen() stay
private:
    struct Port { uint16_t guest = 0, host = 0; bool kept = false; uint64_t used = 0; host_sockets::Socket socket; };
    Port* port(uint16_t guest);
    Port* open(uint16_t guest, bool kept);
    bool own(const Port& port, const Address& from) const;

    Link& link_;
    std::list<Port> ports_;
    std::vector<uint32_t> groups_;
    Bytes room_;
};

}  // namespace nue::legacy::gamecube::usernet
