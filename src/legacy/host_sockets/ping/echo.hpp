// How this system asks: Windows has a call for it, the others a kind of socket that needs no rights.
#pragma once
#include "nue_legacy/host_sockets/ping.hpp"

namespace nue::legacy::host_sockets::host {

Echo echo(const Address& to, const std::vector<uint8_t>& data, uint32_t milliseconds, uint8_t hops);       // waits

}  // namespace nue::legacy::host_sockets::host
