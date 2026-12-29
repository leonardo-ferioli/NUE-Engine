// A console on the cable of the network: it writes its packets by hand and looks at what comes back. No adapter, no processor.
#pragma once
#include "nue_legacy/dol/bridge/testing.hpp"
#include "usernet/datagram.hpp"
#include "usernet/network.hpp"

#include <chrono>
#include <string>
#include <string_view>
#include <thread>

namespace guest {
using namespace nue::legacy;
using namespace nue::legacy::gamecube;
using namespace nue::legacy::gamecube::usernet;

constexpr uint32_t kGateway = 0x0A000001, kSelf = 0x0A000002;
constexpr Mac kSelfMac = {0x00, 0x09, 0xBF, 0x01, 0x02, 0x03};
constexpr Mac kAll = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};

inline View bytes(std::string_view s) { return {reinterpret_cast<const uint8_t*>(s.data()), s.size()}; }
inline std::string text(View v) { return std::string(v.begin(), v.end()); }

struct Frame {
    Bytes whole;
    View to() const { return View(whole).first(6); }
    uint32_t type() const { return get16(&whole[12]); }
    View data() const { return View(whole).subspan(14); }
};

struct Guest {
    dol::ManualClock clock;
    Network network;
    uint32_t address = kSelf;
    uint16_t id = 1;

    explicit Guest(const Place& place = {}, std::vector<uint16_t> udp = {}, std::vector<uint16_t> tcp = {}) : network(clock, place, udp, tcp) {}

    void frame(uint16_t type, View data, const Mac& to = kMac) {
        Bytes f;
        put(f, to);
        put(f, kSelfMac);
        put16(f, type);
        put(f, data);
        if (f.size() < 60) f.resize(60);                     // drivers fill them up
        network.transmit(f);
    }
    static Bytes packet(uint32_t from, uint32_t to, uint8_t protocol, View data, uint16_t id = 1, uint32_t fragment = 0) {
        Bytes p;
        put8(p, 0x45);
        put8(p, 0);
        put16(p, uint32_t(20 + data.size()));
        put16(p, id);
        put16(p, fragment);
        put8(p, 64);
        put8(p, protocol);
        put16(p, 0);
        put32(p, from);
        put32(p, to);
        set16(&p[10], checksum(sum(p)));
        put(p, data);
        return p;
    }
    void ip(uint32_t to, uint8_t protocol, View data) { frame(0x0800, packet(address, to, protocol, data, ++id)); }
    static Bytes datagram(uint32_t from, uint16_t from_port, uint32_t to, uint16_t to_port, View data) {
        Bytes d;
        put16(d, from_port);
        put16(d, to_port);
        put16(d, uint32_t(8 + data.size()));
        put16(d, 0);
        put(d, data);
        set16(&d[6], checksum(sum(d, pseudo(from, to, kUdp, d.size()))));
        return d;
    }
    void udp(uint16_t from_port, uint32_t to, uint16_t to_port, View data) { ip(to, kUdp, datagram(address, from_port, to, to_port, data)); }

    // What is on the cable, if anything.
    bool next(Frame& out) {
        const auto f = network.waiting();
        if (f.empty()) return false;
        out.whole.assign(f.begin(), f.end());
        network.taken();
        return true;
    }
    bool silent() { network.pump(); return network.waiting().empty(); }
    // Waits for something that has to come from the host.
    bool wait(Frame& out) {
        const auto end = std::chrono::steady_clock::now() + std::chrono::seconds(10);
        while (!next(out)) {
            if (std::chrono::steady_clock::now() > end) return false;
            network.pump();
            if (network.waiting().empty()) std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        return true;
    }
};

// The IP packet and the datagram in a frame, checksums and all. `frame` keeps the bytes.
inline bool read(const Frame& frame, Packet& p) { return frame.type() == 0x0800 && look_at(frame.data(), p) == Look::Good; }
inline bool read(const Frame& frame, Packet& p, Datagram& d) { return read(frame, p) && p.protocol == kUdp && p.whole() && look_at(p, d) == Look::Good; }

}  // namespace guest
