#include "nue_legacy/sm83/run.hpp"

namespace nue::legacy::sm83 {

// The entry of an interrupt, five machine cycles. What is enabled is looked at between the two pushes, what is requested after them: the first push can land on FFFF, and a more urgent request can arrive meanwhile.
static void take_interrupt(Context& c) {
    c.ime = 0;
    tick(c, 2);
    write(c, --c.sp, uint8_t(c.pc >> 8));
    const uint8_t enabled = c.ie;
    write(c, --c.sp, uint8_t(c.pc));
    if (c.now >= c.deadline) c.bus.sync(c);                       // the deadline stays in the past: the loop looks again
    const unsigned wanted = enabled & c.iflag & 0x1Fu;
    tick(c, 1);
    if (!wanted) { c.pc = 0; return; }
    unsigned n = 0;
    while (!(wanted >> n & 1)) ++n;
    c.iflag &= uint8_t(~(1u << n));
    c.pc = uint16_t(0x40 + 8 * n);
}

static void tell(const Context& c, Spent what, uint64_t since) {
    if (c.observer && c.observer->spent) c.observer->spent(c.observer->user, c, what, c.now - since);
}

void run(Context& c, uint64_t until) {
    for (;;) {
        if (c.now >= c.deadline) {                                 // the hardware, and everybody who asked for attention
            const uint64_t event = c.bus.sync(c);
            c.deadline = event < until ? event : until;
            if (c.now >= until) return;
        }
        const uint8_t pending = c.ie & c.iflag & 0x1F;
        if (c.halted == 1) {                                       // HALT has just run
            if (!pending) c.halted = 2;
            else {                                                 // it does not sleep: the handler comes back to it, or the byte after it is read twice
                c.halted = 0;
                if (c.ime) c.pc = uint16_t(c.pc - 1); else c.halt_bug = 1;
            }
        }
        if (c.locked || c.stopped || (c.halted && !pending)) {     // asleep: to the next event, in whole machine cycles
            const uint64_t since = c.now;
            if (c.deadline > c.now) c.now += (c.deadline - c.now + c.mcycle - 1) / c.mcycle * c.mcycle;
            tell(c, Spent::asleep, since);
            continue;
        }
        c.halted = 0;
        const bool take = c.ime && pending;                        // before the delay of EI is over
        const bool after_ei = c.ei_delay != 0;
        if (after_ei) { c.ime = 1; c.ei_delay = 0; }
        if (take) {
            const uint64_t since = c.now;
            take_interrupt(c);
            tell(c, Spent::interrupt, since);
            continue;
        }
        if (after_ei) c.deadline = 0;                              // exactly one instruction, then look again
        Function* f = c.halt_bug ? nullptr : lookup(c);
        if (f) { f(c); continue; }
        if (c.observer && c.observer->interpreting) c.observer->interpreting(c.observer->user, c);
        const uint64_t since = c.now;
        step(c);
        tell(c, Spent::interpreting, since);
    }
}

}  // namespace nue::legacy::sm83
