// Between the parts of the Saturn's system module, each in a folder of its own (src/legacy/saturn/system/<part>), so that they are written and tested apart. What they need from outside of the module is in
// nue_legacy/saturn/saturn.hpp.
#pragma once

#include "nue_legacy/saturn/saturn.hpp"
#include "nue_legacy/sh/interrupts.hpp"

namespace nue::legacy::saturn::system {

// A source of interrupts for one processor: the SCU for the master (lines 0 to 31), the devices on each processor's chip (onchip(cpu, ...)). onchip/interrupts.hpp puts them together as the machine's
// sh::InterruptController, with the reset button and the two lines of the slave, and gives each line to the part it belongs to.
class InterruptPart {
public:
    virtual ~InterruptPart() = default;
    virtual void raise(unsigned line) = 0;
    virtual void lower(unsigned line) = 0;
    // The most urgent one that is not masked by the part's own registers, with its level and its vector number; level 0: none.
    virtual sh::Interrupt pending() = 0;
    virtual void accepted(const sh::Interrupt& interrupt) = 0;
};

// The SCU's registers as the BIOS services use them: SYS_SETSCUIM, SYS_CHGSCUIM and the BIOS's own interrupt routine.
class InterruptMask {
public:
    virtual ~InterruptMask() = default;
    virtual uint32_t mask() const = 0;                             // IMS: 1 is masked
    virtual void set_mask(uint32_t mask) = 0;
    virtual void acknowledge(uint32_t keep) = 0;                   // a write to IST: bits written as 0 are cleared
};

}  // namespace nue::legacy::saturn::system
