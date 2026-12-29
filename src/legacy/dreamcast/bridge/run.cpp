// Time: how a program runs until a given one, what happens when the code comes back, and who waits.
//
// The clock has the events of the devices, and the end of a run is none of them: it is one more reason for the code to come back (look_at_clock). There it is left in the middle, wherever it is (sh::park): its frames
// return, and the next run takes it up at the same address. Nothing else happens there, so a run in pieces is the run in one piece.
//
// While a host function waits for a guest function (Context::nesting) nothing can be left: a run goes on past its end then, to the first checkpoint after the host function.
#include "nue_legacy/dreamcast/bridge/machine.hpp"

#include "nue/core.h"
#include "reports.hpp"

#include <algorithm>
#include <utility>

namespace nue::legacy::dreamcast {

using sh::Interrupt;

namespace {
// About twenty minutes of the console's time without anything armed on the clock, in a guest function that the host called: nobody is going to wake it.
constexpr uint64_t kForever = uint64_t(1) << 38;
}  // namespace

// Also undone when the handler of machine::fatal throws, as those of tests do: the machine can be asked and started again.
class Machine::Running {
public:
    Running(Machine& machine, uint64_t end) : machine_(machine) { machine_.running_ = true; machine_.end_ = end; }
    ~Running() {
        machine_.running_ = false;
        machine_.end_ = UINT64_MAX;
        sh::set_float_modes(0);
    }
    Running(const Running&) = delete;
    Running& operator=(const Running&) = delete;
private:
    Machine& machine_;
};

bool Machine::run_until(uint64_t cycles) {
    if (running_) sh::fatal("dreamcast: run_until was called from inside the program that it runs (at %08X)", context_.pc);
    if (stopped_) return false;
    if (clock_.now() >= cycles) return true;
    Context& ctx = context_;
    const Running until(*this, cycles);
    switch (std::exchange(wait_, Wait::none)) {                    // the last run ended in the middle of that
        case Wait::sleep: doze(ctx, base()); break;
        case Wait::host: linger(ctx, base()); break;
        case Wait::none: settle(ctx, base()); break;               // an interrupt can have come with the end
    }
    sh::enter_guest(ctx);
    run(ctx, base(), sh::kHostReturn);
    sh::leave_guest(ctx);
    if (ctx.pc == sh::kHostReturn) {
        stopped_ = true;
        nue_log_write(NUE_LOG_INFO, "dreamcast.bridge", nullptr, 0, "the program returned from its first function: it is over");
    }
    sh::unpark(ctx);                                               // between runs the program counter says where the program is
    return !stopped_;
}

// In the guest's floating point mode, here and back. Time is not looked at here: after a run that was cut the code comes by where it otherwise does not, and would take its interrupts at other places than without the cut.
void Machine::run(Context& ctx, uint8_t* base, uint32_t until) {
    lively_ = clock_.now();
    bool looked = false;                                           // at what the host function that waits had made urgent
    while (ctx.pc != until && ctx.pc != sh::kParked) {
        const uint32_t from = ctx.pc;
        const uint64_t when = ctx.cycles;
        functions_.once(ctx, base);
        if (ctx.pc != from || ctx.cycles != when) { looked = false; continue; }
        // It left its own address and took no time: a host function that waits (abi.hpp).
        const bool urgent = !looked && (ctx.yield_at == 0 || clock_.next() <= when);
        sh::leave_guest(ctx);
        if (urgent) settle(ctx, base); else linger(ctx, base);
        sh::enter_guest(ctx);
        looked = urgent;
    }
    // A host function may have called this, and goes on now: where its caller comes back it can be left again, or has to be.
    ctx.yield_at = stopped_ ? 0 : std::min(ctx.yield_at, end_);
}

void Machine::look_at_clock(Context& ctx) {
    clock_.service();
    if (may_park(ctx)) { ctx.yield_at = std::min(ctx.yield_at, end_); return; }
    const uint64_t now = clock_.now();
    if (clock_.next() != UINT64_MAX) lively_ = now;
    else if (now - lively_ > kForever) sh::fatal("dreamcast: the program waits at %08X (pr %08X) for something that never comes: nothing is armed on the clock", ctx.pc, ctx.pr);
}

void Machine::settle(Context& ctx, uint8_t* base) {
    for (;;) {
        look_at_clock(ctx);
        if (may_park(ctx) && over()) return sh::park(ctx);
        const Interrupt i = pending(ctx);
        if (!sh::accepts<sh::Profile::sh4>(ctx, i)) return;
        if (!deliver(ctx, base, i)) return;                        // it went to another task, or was left in the middle: the frames below find out by themselves
    }
}

bool Machine::deliver(Context& ctx, uint8_t* base, const Interrupt& interrupt) {
    const uint32_t back = ctx.pc;
    interrupts_->accepted(ctx.cpu, interrupt);
    sh::enter_interrupt<sh::Profile::sh4, Memory>(ctx, base, interrupt);
    sh::enter_guest(ctx);
    functions_.once(ctx, base);
    sh::leave_guest(ctx);
    return ctx.pc == back;
}

void Machine::checkpoint(Context& ctx, uint8_t* base) { settle(ctx, base); }
void Machine::sleep(Context& ctx, uint8_t* base) { doze(ctx, base); }

// The processor stops until an interrupt is accepted. Only its level counts: a processor that sleeps takes it with SR.BL set as well.
void Machine::doze(Context& ctx, uint8_t* base) {
    for (;;) {
        look_at_clock(ctx);
        if (may_park(ctx) && over()) { wait_ = Wait::sleep; return sh::park(ctx); }
        const Interrupt i = pending(ctx);
        if (i.level > sh::ops::status::interrupt_mask(ctx)) { deliver(ctx, base, i); return; }
        pass_time(ctx, "sleep");
    }
}

// Nothing that the function waits for can come before the next event. It is called again after that one.
void Machine::linger(Context& ctx, uint8_t* base) {
    const uint64_t next = clock_.next();
    pass_time(ctx, "a host function");
    if (clock_.now() < next) { wait_ = Wait::host; return sh::park(ctx); }
    settle(ctx, base);
}

// To the next event, or to the end of the run when that comes first.
void Machine::pass_time(Context& ctx, const char* what) {
    const uint64_t next = clock_.next(), to = may_park(ctx) ? std::min(next, end_) : next;
    if (to == UINT64_MAX) sh::fatal("dreamcast: %s waits for something that never comes, at %08X (pr %08X): nothing is armed on the clock", what, ctx.pc, ctx.pr);
    if (next == UINT64_MAX && reports_->waits.first(ctx.pc))
        nue_log_write(NUE_LOG_WARN, "dreamcast.bridge", nullptr, 0, "%s waits at %08X (pr %08X), and nothing is armed on the clock that could wake it", what, unsigned(ctx.pc), unsigned(ctx.pr));
    ctx.cycles = std::max(ctx.cycles, to);
}

}  // namespace nue::legacy::dreamcast
