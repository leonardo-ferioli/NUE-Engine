// Sums, comparisons and logic. A long word is worked on in halves: a register that gets one costs clocks that memory hides behind its accesses.
#include "processor.hpp"

namespace nue::legacy::m68k {

uint32_t Processor::add(uint32_t a, uint32_t b, unsigned size, unsigned carry) {
    a &= mask(size);
    b &= mask(size);
    const uint64_t sum = uint64_t(a) + b + carry;
    const uint32_t result = uint32_t(sum) & mask(size);
    unsigned flags = nz(result, size);
    if (sum > mask(size)) flags |= kC | kX;
    if (~(a ^ b) & (a ^ result) & top(size)) flags |= kV;
    set_flags(kConditions, flags);
    return result;
}

// a - b
uint32_t Processor::subtract(uint32_t a, uint32_t b, unsigned size, unsigned borrow) {
    a &= mask(size);
    b &= mask(size);
    const uint32_t result = (a - b - borrow) & mask(size);
    unsigned flags = nz(result, size);
    if (uint64_t(b) + borrow > a) flags |= kC | kX;
    if ((a ^ b) & (a ^ result) & top(size)) flags |= kV;
    set_flags(kConditions, flags);
    return result;
}

void Processor::compare(uint32_t a, uint32_t b, unsigned size) {
    const unsigned kept = sr_ & kX;
    subtract(a, b, size);
    set_flags(kX, kept);
}

// `a` is the destination. A comparison gives it back as it was.
uint32_t Processor::compute(Operation what, uint32_t a, uint32_t b, unsigned size) {
    switch (what) {
    case Operation::add: return add(a, b, size);
    case Operation::subtract: return subtract(a, b, size);
    case Operation::compare: compare(a, b, size); return a;
    case Operation::either: a |= b; break;
    case Operation::both: a &= b; break;
    case Operation::exclusive: a ^= b; break;
    }
    logic(a, size);
    return a;
}

// or, and, add, sub, cmp, eor: between a data register and an operand, to one or the other.
void Processor::binary(unsigned op, unsigned size, Operation what) {
    const unsigned mode = mode_of(op), y = op & 7, x = op >> 9 & 7;
    const bool logical = what == Operation::either || what == Operation::both;
    if (!(op & 0x100)) {
        if (!allowed(logical ? kDataModes : kAll, mode) || (mode == kAddress && size == 1)) return illegal();
        const uint32_t operand = source(mode, y, size);
        set_d(x, compute(what, d_[x], operand, size), size);
        if (size == 4) idle(what != Operation::compare && (mode <= kAddress || mode == kImmediate) ? 4 : 2);
        return;
    }
    if (!allowed(what == Operation::exclusive ? kAlterable : kMemoryAlterable, mode)) return illegal();
    if (mode == kData) {
        set_d(y, compute(what, d_[y], d_[x], size), size);
        return idle(size == 4 ? 4 : 0);
    }
    const uint32_t at = address(mode, y, size);
    const uint32_t value = read(at, size);
    write_back(at, compute(what, value, d_[x], size), size);
}

// ori, andi, subi, addi, eori, cmpi
void Processor::immediate(unsigned op) {
    static constexpr Operation kOperations[8] = {Operation::either, Operation::both, Operation::subtract, Operation::add, Operation::compare, Operation::exclusive, Operation::compare, Operation::compare};
    const unsigned size = size_of(op), mode = mode_of(op), which = op >> 9 & 7;
    const Operation what = kOperations[which];
    if (size == 0 || which == 7) return illegal();
    if (mode == kImmediate && size != 4 && what != Operation::add && what != Operation::subtract && what != Operation::compare) return immediate_to_status(size, what);
    if (!allowed(kAlterable, mode)) return illegal();
    const uint32_t operand = fetch_immediate(size);
    if (mode == kData) {
        set_d(op & 7, compute(what, d_[op & 7], operand, size), size);
        if (size == 4) idle(what == Operation::compare ? 2 : 4);
        return;
    }
    const uint32_t at = address(mode, op & 7, size);
    const uint32_t result = compute(what, read(at, size), operand, size);
    if (what != Operation::compare) write_back(at, result, size);
}

// The same words with the mode of an immediate destination: the condition codes (byte), the status register (word).
void Processor::immediate_to_status(unsigned size, Operation what) {
    if (size == 2 && !privileged()) return;
    const uint32_t kept = size == 2 ? 0u : 0xFF00u;                 // the part of the register that stays
    const uint32_t operand = fetch() & (0xFFFF & ~kept);
    idle(12);
    if (what == Operation::either) set_sr(sr_ | operand);
    else if (what == Operation::both) set_sr(sr_ & (operand | kept));
    else set_sr(sr_ ^ operand);
}

// addq, subq: 1 to 8. An address register is always changed whole, and no flag with it.
void Processor::quick(unsigned op, unsigned size) {
    const unsigned mode = mode_of(op), reg = op & 7;
    const uint32_t operand = op >> 9 & 7 ? op >> 9 & 7 : 8;
    const Operation what = op & 0x100 ? Operation::subtract : Operation::add;
    if (mode == kAddress) {
        if (size == 1) return illegal();
        a_[reg] += what == Operation::add ? operand : 0 - operand;
        return idle(4);
    }
    if (!allowed(kAlterable, mode)) return illegal();
    if (mode == kData) {
        set_d(reg, compute(what, d_[reg], operand, size), size);
        return idle(size == 4 ? 4 : 0);
    }
    const uint32_t at = address(mode, reg, size);
    const uint32_t value = read(at, size);
    write_back(at, compute(what, value, operand, size), size);
}

// adda, suba, cmpa: a word is extended first. Only the comparison has flags.
void Processor::to_address(unsigned op, Operation what) {
    const unsigned mode = mode_of(op), size = op & 0x100 ? 4 : 2, x = op >> 9 & 7;
    if (!allowed(kAll, mode)) return illegal();
    const uint32_t operand = extend(source(mode, op & 7, size), size);
    if (what == Operation::compare) {
        compare(a_[x], operand, 4);
        return idle(2);
    }
    a_[x] += what == Operation::add ? operand : 0 - operand;
    idle(size == 2 || mode <= kAddress || mode == kImmediate ? 4 : 2);
}

// Counts the register down and reads there: the operands of addx, subx, abcd and sbcd in memory. Of a long word the low half comes first.
uint32_t Processor::before(unsigned reg, unsigned size) {
    const uint32_t at = a_[reg] - step_of(reg, size);
    if (size == 4) {
        const uint32_t low = read16(at + 2);
        a_[reg] = at;
        return read16(at) << 16 | low;
    }
    a_[reg] = at;
    return read(at, size);
}

// addx, subx: with the X flag, and Z only ever cleared, for numbers of several words.
void Processor::extended(unsigned op, unsigned size, Operation what) {
    const unsigned x_reg = op >> 9 & 7, y = op & 7;
    const bool memory = (op & 8) != 0;
    uint32_t a = d_[x_reg], b = d_[y];
    if (memory) {
        idle(2);
        b = before(y, size);
        a = before(x_reg, size);
    }
    const bool zero = (sr_ & kZ) != 0;
    const uint32_t result = what == Operation::add ? add(a, b, size, x()) : subtract(a, b, size, x());
    if (!zero) set_flags(kZ, 0);
    if (memory) return write_back(a_[x_reg], result, size);
    set_d(x_reg, result, size);
    if (size == 4) idle(4);
}

// cmpm (Ay)+,(Ax)+
void Processor::compare_memory(unsigned op, unsigned size) {
    const unsigned y = op & 7, x_reg = op >> 9 & 7;
    const uint32_t at = a_[y];
    a_[y] = at + (size == 4 ? 2 : step_of(y, size));                // a long word is counted half by half; it shows only when its address is odd
    const uint32_t b = read(at, size);
    a_[y] = at + step_of(y, size);
    const uint32_t a = read(a_[x_reg], size);
    a_[x_reg] += step_of(x_reg, size);
    compare(a, b, size);
}

// negx, clr, neg, not. The chip reads the operand of clr, too.
void Processor::unary(unsigned op, unsigned size) {
    const unsigned mode = mode_of(op), reg = op & 7;
    if (size == 0 || !allowed(kAlterable, mode)) return illegal();
    const uint32_t at = mode == kData ? 0 : address(mode, reg, size);
    const uint32_t value = mode == kData ? d_[reg] : read(at, size);
    uint32_t result = 0;
    switch (op >> 9 & 3) {
    case 0: {
        const bool zero = (sr_ & kZ) != 0;
        result = subtract(0, value, size, x());
        if (!zero) set_flags(kZ, 0);
        break;
    }
    case 1: logic(0, size); break;
    case 2: result = subtract(0, value, size); break;
    default:
        result = ~value;
        logic(result, size);
        break;
    }
    if (mode != kData) return write_back(at, result, size);
    set_d(reg, result, size);
    if (size == 4) idle(2);
}

void Processor::test(unsigned op, unsigned size) {
    const unsigned mode = mode_of(op);
    if (!allowed(kAlterable, mode)) return illegal();
    logic(source(mode, op & 7, size), size);
}

}  // namespace nue::legacy::m68k
