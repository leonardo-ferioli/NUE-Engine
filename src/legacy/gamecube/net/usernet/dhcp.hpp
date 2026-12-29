// The server that gives the guest its address, if the game or the settings of the console ask for one.
#pragma once
#include "usernet/bytes.hpp"
#include "usernet/place.hpp"

namespace nue::legacy::gamecube::usernet {

constexpr uint16_t kDhcpServer = 67, kDhcpClient = 68;

struct DhcpAnswer { uint32_t to = 0; Bytes message; };
enum class Dhcp : uint32_t { Answered, Nothing /* nothing to say to that */, Strange };
Dhcp dhcp(View request, const Place& place, DhcpAnswer& out);

}  // namespace nue::legacy::gamecube::usernet
