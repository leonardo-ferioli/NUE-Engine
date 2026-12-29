// An IPv4 packet that has been looked at: who sends it to whom, and what is in it.
#pragma once
#include "usernet/bytes.hpp"

namespace nue::legacy::gamecube::usernet {

enum Protocol : uint8_t { kIcmp = 1, kIgmp = 2, kTcp = 6, kUdp = 17 };

struct Packet {
    uint32_t from = 0, to = 0;
    uint16_t id = 0;
    uint8_t protocol = 0;
    uint32_t offset = 0;                                     // of a fragment, in bytes
    bool more = false;                                       // fragments follow
    View header, data;
    bool whole() const { return !more && !offset; }
};
enum class Look : uint32_t { Good, NotIp, Cut, Checksum };
Look look_at(View bytes, Packet& out);                       // `bytes` may be longer than the packet: short frames are filled up

}  // namespace nue::legacy::gamecube::usernet
