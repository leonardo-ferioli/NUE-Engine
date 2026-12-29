// Packets that the guest sends in pieces, because they are longer than a frame.
#pragma once
#include "usernet/packet.hpp"

#include <list>

namespace nue::legacy::gamecube::usernet {

class Fragments {
public:
    // The whole packet once its last piece is here; null until then. It is good until the next call.
    const Packet* add(const Packet& piece);
    void clear() { open_.clear(); }
private:
    struct Open {
        Packet packet;
        Bytes header, data;
        std::vector<bool> have;                              // of 8 bytes each
        size_t length = 0;                                   // 0: the last piece is not here yet
    };
    std::list<Open> open_;                                   // the oldest first
    Open done_;
};

}  // namespace nue::legacy::gamecube::usernet
