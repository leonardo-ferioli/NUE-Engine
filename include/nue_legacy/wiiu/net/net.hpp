// The network of the Wii U: sockets (nsysnet), the state of the connection (nn_ac), nlibcurl, and the services of Nintendo's network as "not available".
#pragma once
#include "nue_legacy/host_sockets/address.hpp"
#include "nue_legacy/wiiu/bridge/runtime.hpp"

#include <memory>

namespace nue::legacy::wiiu {

using host_sockets::Reach;                       // how far the guest's packets may go. The default everywhere: Machine
struct NetDesc { Reach reach = Reach::Machine; };
class Net {
public:
    static std::unique_ptr<Net> create(Runtime& runtime, const NetDesc& desc);
    virtual ~Net() = default;
};

}  // namespace nue::legacy::wiiu
