// The adapter with the network behind it.
#include "broadband/adapter.hpp"
#include "nue_legacy/gamecube/net/net.hpp"
#include "usernet/network.hpp"

#include <utility>

namespace nue::legacy::gamecube {
namespace {
usernet::Place place(Reach reach) {
    if (reach == Reach::Machine) return usernet::choose(reach, {});
    const usernet::Place p = usernet::choose(reach, host_sockets::interfaces());
    if (!p.host) GAMECUBE_NET_LOG(NUE_LOG_WARN, "Broadband Adapter: this machine is in no network: the game reaches this machine only");
    return p;
}

class Plugged final : public Broadband {
public:
    Plugged(dol::Clock& clock, const NetDesc& desc, std::function<void()> interrupt_changed)
        : network_(clock, place(desc.reach), desc.udp_ports, desc.tcp_ports), adapter_(clock, network_, desc.mac, std::move(interrupt_changed)) {}
    void select() override { adapter_.select(); }
    void deselect() override { adapter_.deselect(); }
    uint8_t exchange(uint8_t out) override { return adapter_.exchange(out); }
    void read(std::span<uint8_t> to) override { for (uint8_t& b : to) b = adapter_.exchange(0); }
    void write(std::span<const uint8_t> from) override { for (const uint8_t b : from) adapter_.exchange(b); }
    bool interrupt() const override { return adapter_.interrupt(); }
    void pump() override {
        network_.pump();
        adapter_.look();
    }
private:
    usernet::Network network_;
    bba::Adapter adapter_;
};
}  // namespace

std::unique_ptr<Broadband> Broadband::create(dol::Machine machine, const NetDesc& desc, std::function<void()> interrupt_changed) {
    return std::make_unique<Plugged>(machine.clock, desc, std::move(interrupt_changed));
}

}  // namespace nue::legacy::gamecube
