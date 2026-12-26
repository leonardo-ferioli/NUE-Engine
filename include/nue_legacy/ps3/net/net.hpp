// The network of the PlayStation 3: sockets (sys_net and system calls 700-726), cellNetCtl, and the online services as a console that is not signed in.
#pragma once
#include "nue_legacy/host_sockets/address.hpp"
#include "nue_legacy/ps3/bridge/runtime.hpp"

#include <memory>
#include <string>

namespace nue::legacy::ps3 {

using host_sockets::Reach;                       // how far the guest's packets may go. The default everywhere: Machine
struct NetDesc { Reach reach = Reach::Machine; std::string trophies; /* a folder where the ones the player got are kept */ };
class Net {
public:
    static std::unique_ptr<Net> create(Runtime& runtime, const NetDesc& desc);               // adds sys_net, cellNetCtl, cellHttp, cellSsl, sceNp*, sceNpTrophy
    virtual ~Net() = default;
};

}  // namespace nue::legacy::ps3
