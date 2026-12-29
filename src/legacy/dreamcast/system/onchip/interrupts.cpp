#include "nue_legacy/dreamcast/system/interrupts.hpp"

#include "nue_legacy/dreamcast/system/onchip.hpp"

namespace nue::legacy::dreamcast::system {

namespace { constexpr unsigned kLinesOfHolly = 96; }

InterruptPart& Interrupts::part_of(unsigned line) { return line < kLinesOfHolly ? holly_ : static_cast<InterruptPart&>(chip_); }

void Interrupts::raise(unsigned line) { part_of(line).raise(line); }
void Interrupts::lower(unsigned line) { part_of(line).lower(line); }

sh::Interrupt Interrupts::pending(unsigned) {
    const sh::Interrupt outside = holly_.pending(), inside = chip_.pending();
    return inside.level > outside.level ? inside : outside;
}

void Interrupts::accepted(unsigned, const sh::Interrupt& interrupt) {
    chip_.set_interrupt_event(interrupt.code);
    part_of(interrupt.source).accepted(interrupt);
}

}  // namespace nue::legacy::dreamcast::system
