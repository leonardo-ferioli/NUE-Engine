// Effective addresses: where an operand is, what computing that does to the address registers, and the clocks that it takes besides the words it reads.
#include "processor.hpp"

namespace nue::legacy::m68k {

// d8(An,Xn): the word has the index register (15 to 12), whether it counts whole or as its lower word with a sign (11), and the displacement.
uint32_t Processor::indexed(uint32_t base) {
    const uint32_t word = fetch();
    const uint32_t index = (word & 0x8000 ? a_ : d_)[word >> 12 & 7];
    idle(2);
    return base + (word & 0x800 ? index : extend(index, 2)) + extend(word, 1);
}

uint32_t Processor::address(unsigned mode, unsigned reg, unsigned size) {
    ahead_ = 0;
    program_ = false;
    switch (mode) {
    case kIndirect: return a_[reg];
    case kAfter: {
        const uint32_t at = a_[reg];
        if (size == 4 && (at & 1)) read16(at);                      // the address error of a long word comes before the register moves, that of a word after it
        a_[reg] = at + step_of(reg, size);
        return at;
    }
    case kBefore:
        idle(2);
        ahead_ = size == 4 ? 0 : 2;
        return a_[reg] -= step_of(reg, size);
    case kShort: return extend(fetch(), 2);
    case kLong: return fetch32();
    default: break;
    }
    ahead_ = -2;
    if (mode == kDisplaced) {
        const uint32_t base = a_[reg];
        return base + extend(fetch(), 2);
    }
    if (mode == kIndexed) return indexed(a_[reg]);
    program_ = true;
    const uint32_t base = pc_;                                      // the address of the word with the displacement
    if (mode == kCounterDisplaced) return base + extend(fetch(), 2);
    return indexed(base);
}

uint32_t Processor::source(unsigned mode, unsigned reg, unsigned size) {
    if (mode == kData) return d_[reg] & mask(size);
    if (mode == kAddress) return a_[reg] & mask(size);
    if (mode == kImmediate) return fetch_immediate(size);
    const uint32_t at = address(mode, reg, size);
    return read(at, size);
}

}  // namespace nue::legacy::m68k
