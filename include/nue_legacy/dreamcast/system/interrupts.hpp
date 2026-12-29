// The interrupt controller of the Dreamcast as the bridge asks it: Holly, whose three lines go into the processor from outside with the fixed levels 6, 4 and 2, and the devices on the processor's chip, whose levels
// the program chooses. The higher level goes first; at the same level Holly's does.
//
//   Interrupts interrupts(holly, chip);
//   machine->set_interrupts(&interrupts);
#pragma once

#include "nue_legacy/dreamcast/system/parts.hpp"
#include "nue_legacy/sh/interrupts.hpp"

namespace nue::legacy::dreamcast::system {

class OnChip;

class Interrupts final : public sh::InterruptController {
public:
    Interrupts(InterruptPart& holly, OnChip& chip) : holly_(holly), chip_(chip) {}

    void raise(unsigned line) override;                            // dreamcast::Line: below 96 Holly's
    void lower(unsigned line) override;
    sh::Interrupt pending(unsigned cpu) override;
    void accepted(unsigned cpu, const sh::Interrupt& interrupt) override;                    // INTEVT gets its code

private:
    InterruptPart& part_of(unsigned line);

    InterruptPart& holly_;
    OnChip& chip_;
};

}  // namespace nue::legacy::dreamcast::system
