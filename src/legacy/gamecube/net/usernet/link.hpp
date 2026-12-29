// What the protocols need of the network they are in: a way to the guest, the addresses, the time.
#pragma once
#include "nue_legacy/dol/bridge/bus.hpp"
#include "seen.hpp"
#include "usernet/packet.hpp"
#include "usernet/place.hpp"

namespace nue::legacy::gamecube::usernet {

constexpr size_t kMtu = 1500;                                // of Ethernet: the longest IP packet of one frame

class Link {
public:
    virtual ~Link() = default;
    virtual void send(uint32_t from, uint32_t to, uint8_t protocol, View data) = 0;                  // to the guest, in as many pieces as it takes
    virtual bool room() const = 0;                           // false: the guest is behind. What can wait on the host waits there
    virtual const Place& place() const = 0;
    virtual uint32_t guest() const = 0;                      // the address that the guest uses, whoever gave it; 0: it has not said a word yet
    virtual dol::Clock& clock() = 0;
    virtual Seen& seen() = 0;
};

// Keys for Seen, so that two parts do not share one. The lower 16 bits are the part's own.
enum : uint32_t { kSeenFrame = 1u << 16, kSeenIp = 2u << 16, kSeenIcmp = 3u << 16, kSeenIgmp = 4u << 16, kSeenUdp = 5u << 16, kSeenTcp = 6u << 16, kSeenDns = 7u << 16, kSeenDhcp = 8u << 16 };

}  // namespace nue::legacy::gamecube::usernet
