// A very small TCP of a console, for one connection: the test says what it sends, and it checks that what comes back fits together.
#pragma once
#include "guest.hpp"
#include "nue_test.h"
#include "usernet/tcp/segment.hpp"

#include <algorithm>

namespace guest {

struct TcpGuest {
    Guest& g;
    uint16_t own, other;
    uint32_t next = 1000000, expected = 0;                   // what it sends next, and what it wants to hear next
    uint16_t window = 8192, longest = 1460;
    Frame frame;                                             // of the last segment
    Segment last;

    TcpGuest(Guest& guest, uint16_t own_port, uint16_t other_port) : g(guest), own(own_port), other(other_port) {}

    void raw(uint8_t flags, uint32_t sequence, View data = {}) {
        Segment s;
        s.from = own;
        s.to = other;
        s.sequence = sequence;
        s.acknowledged = flags & kAck ? expected : 0;
        s.flags = flags;
        s.window = window;
        s.longest = flags & kSyn ? longest : uint16_t(0);
        s.data = data;
        g.ip(kGateway, kTcp, write(s, g.address, kGateway));
    }
    void send(uint8_t flags, View data = {}) {
        raw(flags, next, data);
        next += uint32_t(data.size()) + (flags & kSyn ? 1 : 0) + (flags & kFin ? 1 : 0);
    }
    bool look() {                                            // at the frame that is there
        Packet p;
        const bool good = read(frame, p) && p.protocol == kTcp && look_at(p, last) == Look::Good && last.from == other && last.to == own && p.from == kGateway && p.to == g.address;
        CHECK(good);
        return good;
    }
    bool hear() { return g.next(frame) && look(); }          // at once
    bool wait() { return g.wait(frame) && look(); }
    // The next one with one of these flags, or with data; bare acknowledgements are passed over.
    bool wait_for(uint8_t flags) {
        while (wait()) if (last.flags & flags || !last.data.empty()) return true;
        return false;
    }

    bool connect() {
        send(kSyn);
        if (!wait()) return false;
        CHECK_EQ(last.flags, kSyn | kAck);
        CHECK_EQ(last.acknowledged, next);
        CHECK_EQ(last.longest, 1460u);
        expected = last.sequence + 1;
        send(kAck);
        return last.flags == (kSyn | kAck);
    }
    // Takes `bytes` of data as they come, and acknowledges each segment.
    std::string read_bytes(size_t bytes) {
        std::string got;
        while (got.size() < bytes && wait_for(kRst | kFin)) {
            CHECK_EQ(last.sequence, expected);
            if (last.flags & kRst || last.data.empty()) break;
            CHECK(last.data.size() <= longest);
            got += text(last.data);
            expected += uint32_t(last.data.size()) + (last.flags & kFin ? 1 : 0);
            send(kAck);
        }
        return got;
    }
    // The other side has closed.
    bool end() {
        while (!(last.flags & kFin)) if (!wait_for(kFin | kRst) || last.flags & kRst || !last.data.empty()) return false;
        CHECK_EQ(last.sequence, expected);
        ++expected;
        send(kAck);
        return true;
    }
};

}  // namespace guest
