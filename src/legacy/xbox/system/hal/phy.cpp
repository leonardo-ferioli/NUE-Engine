// The part of the network controller that knows the cable. The controller itself is a chip on the bus (the net module), which the host program connects with
// SystemConfig::link_state.
#include "hal/hal.hpp"

namespace nue::legacy::xbox::system::hal {
namespace {
struct Phy {
    uint32_t state = 0;
    bool known = false;
};
uint32_t ask(Kernel& k, bool again) {
    Phy& p = k.state<Phy>();
    if (again || !p.known) {
        p.state = k.config.link_state ? k.config.link_state() : 0;
        p.known = true;
    }
    return p.state;
}

// 1 link, 2 100 Mbit/s, 4 10 Mbit/s, 8 full duplex, 16 half. Without `update` it is what it was the last time: a driver asks with it when the chip says that the link changed.
uint32_t PhyGetLinkState(X86Context& ctx, uint8_t update) { return ask(Kernel::of(ctx), update != 0); }
// The console waits here until both ends of the cable have agreed. Without a cable it succeeds as well.
NtStatus PhyInitialize(X86Context& ctx, uint8_t reset, uint32_t) {
    ask(Kernel::of(ctx), reset != 0);
    return kStatusSuccess;
}
}  // namespace

void add_phy(Exports& e) {
    NUE_XBOX_EXPORT(e, PhyGetLinkState);
    NUE_XBOX_EXPORT(e, PhyInitialize);
}

}  // namespace nue::legacy::xbox::system::hal
