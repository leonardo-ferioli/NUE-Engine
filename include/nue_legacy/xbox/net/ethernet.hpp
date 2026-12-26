// The network controller of the Xbox. Its TCP/IP and the secure link between consoles are part of the game; what leaves this module are Ethernet frames.
//
//   net::Ethernet ethernet(bridge);                                              // no cable: every title plays without a network
//   net::Ethernet ethernet(bridge, {.link = net::make_lan_link(...)});           // consoles in the same house see each other (system link)
//   bridge.attach(kNetBase, kNetSize, ethernet);
#pragma once
#include "nue_legacy/xbox/device.hpp"

#include <array>
#include <memory>
#include <span>
#include <string>

namespace nue::legacy::xbox::net {

// Where frames go and come from.
class Link {
public:
    virtual ~Link() = default;
    virtual void send(std::span<const uint8_t> frame) = 0;                       // the processor's thread
    // Gives `received` every frame that arrives, from any thread, until stop().
    virtual bool start(std::function<void(std::span<const uint8_t> frame)> received) = 0;
    virtual void stop() = 0;
};
// Raw frames in UDP packets to the local network's broadcast address, or to `peers` (address:port). Port 0: 3074, which is what the console's own system link uses.
struct LanConfig { uint16_t port = 0; std::vector<std::string> peers = {}; };
std::unique_ptr<Link> make_lan_link(const LanConfig& config = {});

struct EthernetConfig {
    std::unique_ptr<Link> link = {};                                               // null: the cable is not plugged in
    std::array<uint8_t, 6> address = {0x00, 0x50, 0xF2, 0x00, 0x00, 0x01};       // the same as the kernel's SystemConfig::ethernet_address
};

class Ethernet final : public Device {
public:
    explicit Ethernet(DeviceHost& host, EthernetConfig config = {});
    ~Ethernet() override;
    uint32_t read(uint32_t offset, uint32_t bytes) override;
    void write(uint32_t offset, uint32_t bytes, uint32_t value) override;
    uint32_t link_state() const;                                                 // PhyGetLinkState: 1 link, 2 100 Mbit/s, 4 10 Mbit/s, 8 full duplex, 16 half; 0 without a cable

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace nue::legacy::xbox::net
