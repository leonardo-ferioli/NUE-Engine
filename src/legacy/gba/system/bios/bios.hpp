// The calls of the BIOS (swi). The console (create.cpp) has one of these and sends every call here.
#pragma once
#include "nue_legacy/gba/bridge/machine.hpp"

#include <memory>

namespace nue::legacy::gba {

class Bios {
public:
    static std::unique_ptr<Bios> create();
    virtual ~Bios() = default;
    virtual void reset() = 0;
    // Arguments and results in m.cpu().r. Memory and registers through m, so that they behave as for the guest; the time that a call takes with m.spend(). Halt, IntrWait
    // and VBlankIntrWait wait inside m.halt(). An unknown number is named in the log once and changes nothing.
    virtual void call(Machine& m, uint32_t number) = 0;
};

}  // namespace nue::legacy::gba
