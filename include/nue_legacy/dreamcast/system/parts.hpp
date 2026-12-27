// Between the two halves of the Dreamcast's system module that interrupts and transfers pass through, each in folders of its own (src/legacy/dreamcast/system/holly and .../onchip), so that they are written and
// tested apart. What they need from outside of the module is in nue_legacy/dreamcast/dreamcast.hpp.
#pragma once

#include "nue_legacy/dreamcast/dreamcast.hpp"
#include "nue_legacy/sh/interrupts.hpp"

namespace nue::legacy::dreamcast::system {

// A source of interrupts: Holly has the lines 0 to 95 and answers with level 6, 4 or 2 and the codes 0x320, 0x360, 0x3A0; the devices on the processor's chip have the others, with the levels of IPRA to IPRC.
// onchip/interrupts.hpp puts both together as the machine's sh::InterruptController: the higher level first, at the same level Holly's; accepted() writes INTEVT.
class InterruptPart {
public:
    virtual ~InterruptPart() = default;
    virtual void raise(unsigned line) = 0;
    virtual void lower(unsigned line) = 0;
    virtual sh::Interrupt pending() = 0;                           // the most urgent one that the part's own registers let through; level 0: none
    virtual void accepted(const sh::Interrupt& interrupt) { (void)interrupt; }
};

// Channel 2 of the DMA controller on the chip, which Holly starts for the tile accelerator (SB_C2DST): where the data come from is in the chip's registers.
class DmaChannel2 {
public:
    virtual ~DmaChannel2() = default;
    virtual bool open() const = 0;                                 // DMAOR is 0x8201 and the channel is switched on: otherwise the transfer is refused
    virtual uint32_t source() const = 0;                           // SAR2, a physical address
    virtual void finished(uint32_t bytes) = 0;                     // the count is 0 and TE is set; SAR2 has moved on
};

}  // namespace nue::legacy::dreamcast::system
