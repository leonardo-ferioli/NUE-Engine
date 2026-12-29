// All TCP connections of the guest: which one a segment belongs to, and the ports where others may reach the game.
#pragma once
#include "usernet/tcp/connection.hpp"

#include <list>

namespace nue::legacy::gamecube::usernet {

class Tcp {
public:
    explicit Tcp(Link& link) : link_(link) {}
    void listen(uint16_t port);                              // who connects to it on the host is connected to the guest's port of the same number
    void from_guest(const Packet& packet);
    void pump();
    void reset();                                            // the ports of listen() stay
private:
    struct Door { uint16_t port = 0; host_sockets::Socket socket; };
    void accept(Door& door);
    void strange(const Segment& segment, const Packet& packet);

    Link& link_;
    std::list<Connection> connections_;
    std::list<Door> doors_;
};

}  // namespace nue::legacy::gamecube::usernet
