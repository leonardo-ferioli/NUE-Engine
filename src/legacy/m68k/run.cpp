// From one instruction to the next: time, interrupts, tracing, stopping, starting again.
#include "processor.hpp"

#include "nue/core.h"

namespace nue::legacy::m68k {

// An address error of `work` is an exception of its own. One inside that is the end: the 68000 halts until somebody resets it.
template <class Work> void Processor::guarded(Work&& work) {
    try {
        work();
        return;
    } catch (const AddressFault& fault) {
        try {
            address_error(fault);
            return;
        } catch (const AddressFault&) {
        }
    }
    complain(told_halt_, "ends in an address error that has no stack or no handler: the processor halts");
    entering_ = false;
    state_ = State::halted;
}

void Processor::complain(bool& told, const char* what) {
    if (told) return;
    told = true;
    nue_log_write(NUE_LOG_WARN, "m68k", nullptr, 0, "%04X at %06X %s (said once for each processor)", unsigned(opcode_), unsigned(start_ & kBusAddress), what);
}

void Processor::step() {
    guarded([this] {
        start_ = pc_;
        ahead_ = 2;
        program_ = false;
        trace_ = (sr_ & kTrace) != 0;
        if (pc_ & 1) throw AddressFault{pc_, pc_, true, true};      // only registers that were set from outside
        opcode_ = uint16_t(fetch());
        execute(opcode_);
    });
}

void Processor::interrupt() {
    const unsigned level = seven_ ? 7 : level_;
    seven_ = false;
    guarded([this, level] { exception(kInterrupts + level, 18, pc_, level); });
}

void Processor::start_again() {
    start_again_ = false;
    state_ = State::running;
    trace_ = entering_ = seven_ = false;
    set_sr(kSupervisor | kInterruptMask);
    const uint32_t bytes[2] = {0, 4};
    uint32_t vector[2];
    for (int i = 0; i < 2; ++i) {
        const uint32_t high = bus_.read16(bytes[i]);
        vector[i] = high << 16 | bus_.read16(bytes[i] + 2);
    }
    a_[7] = vector[0];
    pc_ = start_ = vector[1];
    if (pc_ & 1) {
        nue_log_write(NUE_LOG_WARN, "m68k", nullptr, 0, "reset to %08X, an odd address: the processor halts", unsigned(pc_));
        state_ = State::halted;
    }
}

void Processor::reset() {
    if (running_) {
        start_again_ = true;                                        // after the instruction whose access brought us here
        return;
    }
    owed_ += 40;
    start_again();
}

int Processor::run(int clocks) {
    if (clocks <= 0) return 0;
    clocks_ = owed_;
    owed_ = 0;
    leave_ = false;
    running_ = true;
    while (clocks_ < clocks && !leave_) {
        if (state_ == State::halted) {
            clocks_ = clocks;
        } else if (trace_) {
            trace_ = false;
            guarded([this] { exception(kTraced, 8, pc_); });
        } else if (seven_ || level_ > unsigned(sr_ >> 8 & 7)) {
            interrupt();
        } else if (state_ == State::stopped) {
            clocks_ = clocks;
        } else {
            step();
        }
        if (start_again_) {
            clocks_ += 40;
            start_again();
        }
    }
    running_ = false;
    return clocks_;
}

void Processor::set_interrupt(unsigned level) {
    level &= 7;
    if (level == 7 && level_ != 7) seven_ = true;
    level_ = level;
}

Registers Processor::registers() const {
    Registers r;
    for (int i = 0; i < 8; ++i) {
        r.d[i] = d_[i];
        r.a[i] = a_[i];
    }
    r.pc = pc_;
    r.sr = sr_;
    r.ssp = sr_ & kSupervisor ? a_[7] : other_stack_;
    r.usp = sr_ & kSupervisor ? other_stack_ : a_[7];
    return r;
}

void Processor::set_registers(const Registers& r) {
    for (int i = 0; i < 8; ++i) {
        d_[i] = r.d[i];
        a_[i] = r.a[i];
    }
    pc_ = r.pc;
    sr_ = r.sr & kStatusBits;
    other_stack_ = sr_ & kSupervisor ? r.usp : r.ssp;
    state_ = State::running;
    trace_ = false;
}

}  // namespace nue::legacy::m68k
