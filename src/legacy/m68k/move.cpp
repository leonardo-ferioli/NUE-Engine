// What carries data from one place to another: move in all its forms, movem, movep, lea, pea, link, unlk, exg, swap, ext, and the status register.
#include "processor.hpp"

namespace nue::legacy::m68k {

void Processor::move(unsigned op, unsigned size) {
    const unsigned from = mode_of(op), reg = op >> 9 & 7, to = mode_of(op >> 6 & 7, reg);
    if (!allowed(kAll, from) || (from == kAddress && size == 1)) return illegal();
    if (to == kAddress) {
        if (size == 1) return illegal();
        const uint32_t value = source(from, op & 7, size);
        a_[reg] = extend(value, size);
        return;
    }
    if (!allowed(kAlterable, to)) return illegal();
    const uint32_t value = source(from, op & 7, size);
    if (to == kData) {
        set_d(reg, value, size);
        return logic(value, size);
    }
    const uint16_t before = sr_;
    logic(value, size);
    uint32_t at;
    if (to == kAfter) {
        at = a_[reg];
    } else if (to == kBefore) {
        // No clocks for counting down: the word after the instruction is read meanwhile, before the write and not after it as elsewhere. The frame of an address error shows it.
        at = a_[reg] - step_of(reg, size);
        if (size != 1 && (at & 1)) clocks_ += 4;
        if (size == 2 && (at & 1)) opcode_ = bus_.read16(pc_ & kBusAddress);
        if (size != 4) a_[reg] = at;
    } else {
        at = address(to, reg, size);
    }
    ahead_ = to >= kDisplaced ? 0 : 2;
    if (size != 1 && (at & 1)) {
        if (to == kLong && from >= kIndirect && from < kImmediate) {                    // its second half is read after the write when the first operand was in memory
            ahead_ = -2;
            clocks_ -= 4;
        }
        if (size == 4) move_long_fault(value, from, to, before);
    }
    if (to == kBefore) write_back(at, value, size);
    else write(at, value, size);
    if (to == kAfter) a_[reg] = at + step_of(reg, size);
    if (to == kBefore) a_[reg] = at;
}

// The condition codes of a long word come in two steps, and an address error at the write finds them half done. What is stacked then depends on where the two operands are.
void Processor::move_long_fault(uint32_t value, unsigned from, unsigned to, uint16_t before) {
    const bool simple = to == kIndirect || to == kAfter;
    if (from >= kIndirect && from < kImmediate) {
        if (simple || to == kLong) logic(value, 2);
    } else if (simple) {
        sr_ = before;
    } else if (to == kDisplaced || to == kIndexed) {
        sr_ = uint16_t((before & ~(kN | kZ)) | (sr_ & kN));
    }
}

// The list has a bit for each register, d0 in bit 0 and a7 in bit 15; the other way round when the address counts down, so that memory looks the same.
void Processor::movem_to_memory(unsigned op) {
    const unsigned mode = mode_of(op), reg = op & 7, size = op & 0x40 ? 4 : 2;
    if (!allowed(kMovemTo, mode)) return illegal();
    const uint32_t list = fetch();
    if (mode == kBefore) {
        uint32_t at = a_[reg];
        for (unsigned i = 0; i < 16; ++i) {
            if (!(list >> i & 1)) continue;
            at -= size;
            write_back(at, i < 8 ? a_[7 - i] : d_[15 - i], size);                       // a_[reg] itself as it was before
        }
        a_[reg] = at;
        return;
    }
    uint32_t at = address(mode, reg, size);
    ahead_ = 2;
    for (unsigned i = 0; i < 16; ++i) {
        if (!(list >> i & 1)) continue;
        write(at, i < 8 ? d_[i] : a_[i - 8], size);
        at += size;
    }
}

// The chip reads one word more than the list asks for, behind the last one, and drops it.
void Processor::movem_from_memory(unsigned op) {
    const unsigned mode = mode_of(op), reg = op & 7, size = op & 0x40 ? 4 : 2;
    if (!allowed(kMovemFrom, mode)) return illegal();
    const uint32_t list = fetch();
    uint32_t at = mode == kAfter ? a_[reg] : address(mode, reg, size);
    ahead_ = 2;
    for (unsigned i = 0; i < 16; ++i) {
        if (!(list >> i & 1)) continue;
        const uint32_t value = extend(read(at, size), size);
        (i < 8 ? d_[i] : a_[i - 8]) = value;
        at += size;
    }
    read16(at);
    if (mode == kAfter) a_[reg] = at;
}

// Every other byte, for devices that hang on half of the bus.
void Processor::movep(unsigned op) {
    uint32_t& d = d_[op >> 9 & 7];
    const unsigned bytes = op & 0x40 ? 4 : 2;
    const uint32_t base = a_[op & 7];
    const uint32_t at = base + extend(fetch(), 2);
    if (op & 0x80) {
        for (unsigned i = 0; i < bytes; ++i) write8(at + 2 * i, d >> 8 * (bytes - 1 - i));
        return;
    }
    uint32_t value = 0;
    for (unsigned i = 0; i < bytes; ++i) value = value << 8 | read8(at + 2 * i);
    set_d(op >> 9 & 7, value, bytes);
}

void Processor::load_address(unsigned op) {
    const unsigned mode = mode_of(op);
    if (!allowed(kControl, mode)) return illegal();
    const uint32_t at = address(mode, op & 7, 4);
    if (mode == kIndexed || mode == kCounterIndexed) idle(2);
    a_[op >> 9 & 7] = at;
}

void Processor::push_address(unsigned op) {
    const unsigned mode = mode_of(op);
    if (!allowed(kControl, mode)) return illegal();
    const uint32_t at = address(mode, op & 7, 4);
    if (mode == kIndexed || mode == kCounterIndexed) idle(2);
    push32(at);
}

void Processor::link(unsigned reg) {
    const uint32_t room = extend(fetch(), 2);
    push32(a_[reg]);                                                // of a7 what it was before
    a_[reg] = a_[7];
    a_[7] += room;
}

void Processor::unlink(unsigned reg) {
    const uint32_t at = a_[reg];
    const uint32_t value = read32(at);
    a_[7] = at + 4;
    a_[reg] = value;
}

void Processor::exchange(unsigned op) {
    const unsigned x = op >> 9 & 7, y = op & 7;
    uint32_t *a, *b;
    switch (op >> 3 & 31) {
    case 0x08: a = &d_[x]; b = &d_[y]; break;
    case 0x09: a = &a_[x]; b = &a_[y]; break;
    case 0x11: a = &d_[x]; b = &a_[y]; break;
    default: return illegal();
    }
    const uint32_t kept = *a;
    *a = *b;
    *b = kept;
    idle(2);
}

void Processor::swap(unsigned reg) {
    d_[reg] = d_[reg] >> 16 | d_[reg] << 16;
    logic(d_[reg], 4);
}

void Processor::extend_register(unsigned op) {
    const unsigned size = op & 0x40 ? 4 : 2;                        // to a long word from a word, to a word from a byte
    const uint32_t value = extend(d_[op & 7], size / 2);
    set_d(op & 7, value, size);
    logic(value, size);
}

// Anybody may read it on a 68000. In memory the chip reads before it writes.
void Processor::move_from_sr(unsigned op) {
    const unsigned mode = mode_of(op);
    if (!allowed(kAlterable, mode)) return illegal();
    if (mode == kData) {
        set_d(op & 7, sr_, 2);
        return idle(2);
    }
    const uint32_t at = address(mode, op & 7, 2);
    read16(at);
    write16(at, sr_);
}

void Processor::move_to_status(unsigned op, bool all) {
    const unsigned mode = mode_of(op);
    if (!allowed(kDataModes, mode)) return illegal();
    if (all && !privileged()) return;
    const uint32_t value = source(mode, op & 7, 2);
    idle(8);
    set_sr(all ? value : (sr_ & 0xFF00u) | (value & 0xFF));
}

}  // namespace nue::legacy::m68k
