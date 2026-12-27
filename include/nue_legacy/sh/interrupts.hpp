// Between the modules that raise interrupts and the bridge that delivers them. A console's system layer has the interrupt controller (the SCU and the on-chip controller of the Saturn, Holly and INTC of the
// Dreamcast) and implements this; the bridge asks it at a checkpoint and knows nothing of masks and priorities.
#pragma once

#include <cstdint>

namespace nue::legacy::sh {

struct Interrupt {
    unsigned level = 0;                        // 1 to 15; 16: cannot be masked; 0: there is none
    uint32_t code = 0;                         // SH-2: the vector number. SH-4: what INTEVT gets
    unsigned source = 0;                       // the controller's own number, given back in accepted()
};

class InterruptController {
public:
    virtual ~InterruptController() = default;
    // The console's line numbers (machine::Bus::raise and lower end here).
    virtual void raise(unsigned line) = 0;
    virtual void lower(unsigned line) = 0;
    // The one that processor `cpu` would take now, the most urgent first. The bridge compares its level with the processor's mask.
    virtual Interrupt pending(unsigned cpu) = 0;
    // The processor took it.
    virtual void accepted(unsigned cpu, const Interrupt& interrupt) { (void)cpu; (void)interrupt; }
};

}  // namespace nue::legacy::sh
