// The Wii's network as devices of IOS: sockets (/dev/net/ip/top), their set-up (/dev/net/ncd/manage), TLS (/dev/net/ssl), the services that are gone (/dev/net/kd).
#pragma once
#include "nue_legacy/host_sockets/address.hpp"
#include "nue_legacy/wii/bridge/ios.hpp"

#include <memory>

namespace nue::legacy::wii {

using host_sockets::Reach;                       // how far the guest's packets may go. The default everywhere: Machine
struct NetDesc { Reach reach = Reach::Machine; };
class Net {
public:
    static std::unique_ptr<Net> create(Machine machine, Ios& ios, const NetDesc& desc);      // adds its devices; works at the clock's events, no call blocks the guest
    virtual ~Net() = default;
};

}  // namespace nue::legacy::wii
