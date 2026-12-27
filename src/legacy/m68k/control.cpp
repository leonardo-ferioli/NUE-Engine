// Where the program goes on: branches, jumps, calls and returns, and what stops it.
#include "processor.hpp"

namespace nue::legacy::m68k {

bool Processor::condition(unsigned op) const {
    const bool c = (sr_ & kC) != 0, v = (sr_ & kV) != 0, z = (sr_ & kZ) != 0, n = (sr_ & kN) != 0;
    bool holds = true;
    switch (op >> 9 & 7) {
    case 0: break;                                                  // t, f
    case 1: holds = !c && !z; break;                                // hi, ls
    case 2: holds = !c; break;                                      // cc, cs
    case 3: holds = !z; break;                                      // ne, eq
    case 4: holds = !v; break;                                      // vc, vs
    case 5: holds = !n; break;                                      // pl, mi
    case 6: holds = n == v; break;                                  // ge, lt
    default: holds = !z && n == v; break;                           // gt, le
    }
    return holds != ((op & 0x100) != 0);
}

// The time of what follows: `jump` pays for one word at the target, the instruction for its own. The second word of an instruction that jumps was there before it began and nothing is read in its place, so that is taken off.

// bra, bsr, bcc. A displacement of 0 stands for one of 16 bits in the next word.
void Processor::branch(unsigned op) {
    const uint32_t base = pc_;
    uint32_t displacement = extend(op, 1);
    const bool word = displacement == 0;
    if (word) displacement = extend(fetch(), 2);
    const uint32_t target = base + displacement;
    const bool call = (op >> 8 & 15) == 1;
    if (!call && !condition(op)) return idle(4);
    idle(word ? 2 - 4 : 2);
    if (call) push32(pc_);
    jump(target, call ? target : start_ + 2);
}

// dbcc: ends when the condition holds or when the counter, a word, goes from 0 to -1.
void Processor::count_and_branch(unsigned op) {
    const uint32_t base = pc_;
    const uint32_t target = base + extend(fetch(), 2);
    if (condition(op)) return idle(4);
    const uint32_t left = (d_[op & 7] - 1) & 0xFFFF;
    if (left == 0xFFFF) {
        set_d(op & 7, left, 2);
        return idle(6);
    }
    idle(2 - 4);
    jump(target, start_ + 4);
    set_d(op & 7, left, 2);
}

// scc: the chip reads the byte before it writes it.
void Processor::set_byte(unsigned op) {
    const unsigned mode = mode_of(op);
    if (!allowed(kAlterable, mode)) return illegal();
    const uint32_t value = condition(op) ? 0xFF : 0;
    if (mode == kData) {
        set_d(op & 7, value, 1);
        return idle(value ? 2 : 0);
    }
    const uint32_t at = address(mode, op & 7, 1);
    read8(at);
    write8(at, value);
}

// jmp, jsr. The first word at the target is read before the return address is stacked.
void Processor::go(unsigned op, bool back) {
    const unsigned mode = mode_of(op);
    if (!allowed(kControl, mode)) return illegal();
    const uint32_t target = address(mode, op & 7, 4);
    const uint32_t next = pc_;
    switch (mode) {
    case kIndirect: break;
    case kIndexed: case kCounterIndexed: idle(4 - 4); break;        // and 2 in address()
    case kLong: idle(0 - 4); break;
    default: idle(2 - 4); break;
    }
    jump(target, back ? next : start_ + 2);
    if (back) push32(next);
}

// rts; rtr, which takes the condition codes from the stack first; rte, which takes the whole status register.
void Processor::return_from(bool status, bool all) {
    if (all && !privileged()) return;
    uint32_t value = 0;
    if (status) value = read16(a_[7]);
    const uint32_t target = read32(a_[7] + (status ? 2 : 0));
    a_[7] += status ? 6 : 4;
    if (status) set_sr(all ? value : (sr_ & 0xFF00u) | (value & 0xFF));
    jump(target, start_ + 2);
}

// chk: a trap for a word below 0 or above the bound.
void Processor::check(unsigned op) {
    const unsigned mode = mode_of(op);
    if (!allowed(kDataModes, mode)) return illegal();
    const int32_t bound = int32_t(extend(source(mode, op & 7, 2), 2));
    const int32_t value = int32_t(extend(d_[op >> 9 & 7], 2));
    logic(uint32_t(value), 2);
    if (value >= 0 && value <= bound) return idle(6);
    exception(kCheck, value > bound || bound - value > 0x7FFF ? 8 : 10, pc_);                   // the chip looks at the difference first, a word that may overflow, and then at the sign
}

void Processor::stop() {
    if (!privileged()) return;
    set_sr(fetch());
    idle(0 - 4);
    state_ = State::stopped;
}

// The line that resets the devices is held for 124 clocks. What the board does with it is the bus's: the Saturn's sound board has the processor itself on it.
void Processor::reset_devices() {
    if (!privileged()) return;
    idle(128);
    bus_.reset_instruction();
}

}  // namespace nue::legacy::m68k
