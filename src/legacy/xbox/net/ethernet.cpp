#include "nue_legacy/xbox/net/ethernet.hpp"

namespace nue::legacy::xbox::net {

// package xbox-net
struct Ethernet::Impl { EthernetConfig config; };
Ethernet::Ethernet(DeviceHost&, EthernetConfig config) : impl_(new Impl{std::move(config)}) {}
Ethernet::~Ethernet() = default;
uint32_t Ethernet::read(uint32_t, uint32_t) { return 0; }
void Ethernet::write(uint32_t, uint32_t, uint32_t) {}
uint32_t Ethernet::link_state() const { return impl_->config.link ? 1 | 2 | 8 : 0; }
std::unique_ptr<Link> make_lan_link(const LanConfig&) { return nullptr; }

}  // namespace nue::legacy::xbox::net
