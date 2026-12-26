#include "module.hpp"

namespace nue::legacy::ps4 {
namespace net {
static NetworkConfig& state() { static auto* c = new NetworkConfig; return *c; }
const NetworkConfig& configuration() { return state(); }
}  // namespace net

void add_network(const NetworkConfig& config) {
    net::state() = config;
    net::add_socket();
    net::add_control();
    net::add_http();
    net::add_online();
}

}  // namespace nue::legacy::ps4
