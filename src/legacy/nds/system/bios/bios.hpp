// The calls of the two BIOSes (swi). The console has one of these and sends every call here.
#pragma once
#include "nue_legacy/nds/bridge/machine.hpp"

#include <memory>

namespace nue::legacy::nds {

class Bios {
public:
    static std::unique_ptr<Bios> create();
    virtual ~Bios() = default;
    virtual void reset() = 0;
    // Arguments and results in m.cpu(p).r. The callback versions of the decompression calls enter the guest (arm::a32_call). The ARM7's calls that only the ARM7 has give what
    // that processor's do; an unknown number is named in the log once and changes nothing.
    virtual void call(Machine& m, Processor p, uint32_t number) = 0;
};

}  // namespace nue::legacy::nds
