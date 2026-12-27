// From a word to its instruction. The groups of the manual's operation code map are the upper four bits; every word that is no instruction ends in `illegal`, here or where the addressing modes are looked at.
#include "processor.hpp"

namespace nue::legacy::m68k {

void Processor::execute(unsigned op) {
    const unsigned size = size_of(op);
    const unsigned mode = op >> 3 & 7;
    const bool upper = (op & 0x100) != 0;
    switch (op >> 12) {
    case 0x0:
        if (upper) return mode == 1 ? movep(op) : bit(op, false);
        return (op >> 9 & 7) == 4 ? bit(op, true) : immediate(op);
    case 0x1: return move(op, 1);
    case 0x2: return move(op, 4);
    case 0x3: return move(op, 2);
    case 0x4: return line_4(op);
    case 0x5:
        if (size) return quick(op, size);
        return mode == 1 ? count_and_branch(op) : set_byte(op);
    case 0x6: return branch(op);
    case 0x7: {
        if (upper) return illegal();
        uint32_t& d = d_[op >> 9 & 7];
        d = extend(op, 1);
        return logic(d, 4);
    }
    case 0x8:
        if (!size) return divide(op);
        if ((op & 0x1F0) == 0x100) return decimal(op, false);
        return binary(op, size, Operation::either);
    case 0x9:
        if (!size) return to_address(op, Operation::subtract);
        if ((op & 0x130) == 0x100) return extended(op, size, Operation::subtract);
        return binary(op, size, Operation::subtract);
    case 0xA: return refuse(kLineA);
    case 0xB:
        if (!size) return to_address(op, Operation::compare);
        if (!upper) return binary(op, size, Operation::compare);
        return mode == 1 ? compare_memory(op, size) : binary(op, size, Operation::exclusive);
    case 0xC:
        if (!size) return multiply(op);
        if ((op & 0x1F0) == 0x100) return decimal(op, true);
        if ((op & 0x130) == 0x100) return exchange(op);
        return binary(op, size, Operation::both);
    case 0xD:
        if (!size) return to_address(op, Operation::add);
        if ((op & 0x130) == 0x100) return extended(op, size, Operation::add);
        return binary(op, size, Operation::add);
    case 0xE: return shift(op);
    default: return refuse(kLineF);
    }
}

void Processor::line_4(unsigned op) {
    const unsigned size = size_of(op);
    const bool on_register = (op >> 3 & 7) == 0;
    if (op & 0x100) return size == 0 ? load_address(op) : size == 4 ? check(op) : illegal();
    switch (op >> 9 & 7) {
    case 0: return size ? unary(op, size) : move_from_sr(op);
    case 1: return unary(op, size);
    case 2: return size ? unary(op, size) : move_to_status(op, false);
    case 3: return size ? unary(op, size) : move_to_status(op, true);
    case 4:
        if (size == 1) return negate_decimal(op);
        if (size == 2) return on_register ? swap(op & 7) : push_address(op);
        return on_register ? extend_register(op) : movem_to_memory(op);
    case 5:
        if (op == 0x4AFC) return illegal();                         // the word that is illegal by name
        return size ? test(op, size) : test_and_set(op);
    case 6: return size == 4 || size == 0 ? movem_from_memory(op) : illegal();
    default: return line_4e(op);
    }
}

void Processor::line_4e(unsigned op) {
    const unsigned reg = op & 7;
    if (op & 0x80) return go(op, (op & 0x40) == 0);
    if (!(op & 0x40)) return illegal();
    switch (op >> 3 & 7) {
    case 0: case 1: return exception(kTraps + (op & 15), 4, pc_);
    case 2: return link(reg);
    case 3: return unlink(reg);
    case 4:                                                         // move An,usp and back: for the supervisor the other stack pointer is the user's
        if (privileged()) other_stack_ = a_[reg];
        return;
    case 5:
        if (privileged()) a_[reg] = other_stack_;
        return;
    case 6: break;
    default: return illegal();
    }
    switch (reg) {
    case 0: return reset_devices();
    case 1: return;                                                 // nop
    case 2: return stop();
    case 3: return return_from(true, true);
    case 5: return return_from(false, false);
    case 6:                                                         // trapv
        if (sr_ & kV) exception(kOverflow, 4, pc_);
        return;
    case 7: return return_from(true, false);
    default: return illegal();
    }
}

}  // namespace nue::legacy::m68k
