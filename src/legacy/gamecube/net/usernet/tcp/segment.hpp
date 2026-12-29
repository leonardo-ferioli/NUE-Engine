// One TCP segment, read and written.
#pragma once
#include "usernet/packet.hpp"

namespace nue::legacy::gamecube::usernet {

enum : uint8_t { kFin = 0x01, kSyn = 0x02, kRst = 0x04, kPsh = 0x08, kAck = 0x10, kUrg = 0x20 };

struct Segment {
    uint16_t from = 0, to = 0;                               // ports
    uint32_t sequence = 0, acknowledged = 0;
    uint8_t flags = 0;
    uint16_t window = 0;
    uint16_t longest = 0;                                    // how much data the sender wants in a segment; 0: it does not say. Only with kSyn
    View data;
    uint32_t length() const { return uint32_t(data.size()) + (flags & kSyn ? 1 : 0) + (flags & kFin ? 1 : 0); }          // in the numbers of the sequence
};
Look look_at(const Packet& packet, Segment& out);
Bytes write(const Segment& segment, uint32_t from, uint32_t to);

// Sequence numbers go round.
constexpr bool before(uint32_t a, uint32_t b) { return int32_t(a - b) < 0; }
constexpr bool after(uint32_t a, uint32_t b) { return before(b, a); }

}  // namespace nue::legacy::gamecube::usernet
