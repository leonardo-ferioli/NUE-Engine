#include "seh/instruction.hpp"

#include "seh/records.hpp"

#include "nue_legacy/x86/ops_muldiv.h"

#include <bit>
#include <cstring>

namespace nue::legacy::xbox::system::seh {
namespace {

struct Code {
    Kernel& k;
    uint32_t at;
    bool good = true;
    uint8_t byte() {
        if (!good || !k.memory().mapped(at)) { good = false; return 0; }
        return *k.ptr<uint8_t>(at++);
    }
    uint32_t word() {
        uint32_t v = 0;
        for (unsigned n = 0; n < 4; ++n) v |= uint32_t(byte()) << 8 * n;
        return v;
    }
};

// The byte behind the opcode, the one that may follow it, and the distance.
void read_operand(const X86Context& ctx, Code& code, Instruction& i, uint32_t segment) {
    const uint8_t byte = code.byte(), mode = byte >> 6;
    uint8_t base = byte & 7;
    i.digit = byte >> 3 & 7;
    if (mode == 3) { i.reg = base; return; }
    i.in_memory = true;
    i.address = segment;
    if (base == 4) {
        const uint8_t scaled = code.byte(), index = scaled >> 3 & 7;
        base = scaled & 7;
        if (index != 4) i.address += ctx.r[index].u32 << (scaled >> 6);
    }
    if (mode == 0 && base == 5) i.address += code.word();
    else i.address += ctx.r[base].u32;
    if (mode == 1) i.address += uint32_t(int32_t(int8_t(code.byte())));
    if (mode == 2) i.address += code.word();
}

template <class T> T load(X86Context& ctx, uint32_t address) {
    T v;
    std::memcpy(&v, Kernel::of(ctx).ptr<uint8_t>(address), sizeof(T));
    return v;
}
template <class T> uint32_t divide(X86Context& ctx, const Instruction& i) {
    T by;
    if (i.in_memory) by = load<T>(ctx, i.address);
    else if constexpr (sizeof(T) == 1) by = i.reg & 4 ? ctx.r[i.reg & 3].h : ctx.r[i.reg].l;
    else by = T(ctx.r[i.reg].u32);
    return i.digit == 6 ? x86::x86_div<T>(ctx, by) : x86::x86_idiv<T>(ctx, by);
}
template <class T> uint32_t check_bounds(X86Context& ctx, const Instruction& i) {
    const int32_t index = x86::x86_signed<T>(T(ctx.r[i.digit].u32));
    return index < x86::x86_signed<T>(load<T>(ctx, i.address)) || index > x86::x86_signed<T>(load<T>(ctx, i.address + uint32_t(sizeof(T)))) ? kArrayBounds : 0;
}
// Of several exceptions that are not masked the lowest speaks. The invalid operation of a full or empty stack has a code of its own.
uint32_t float_fault(const X86Context& ctx) {
    static constexpr uint32_t kCodes[6] = {0xC0000090, 0xC000008D, 0xC000008E, 0xC0000091, 0xC0000093, 0xC000008F};
    const unsigned pending = ctx.fsw & ~ctx.fcw & x86::X87_EXCEPTIONS;
    if (!pending) return 0;
    return (pending & x86::X87_IE) && (ctx.fsw & x86::X87_SF) ? 0xC0000092 : kCodes[std::countr_zero(pending)];
}
}  // namespace

Instruction read_instruction(X86Context& ctx, uint32_t address) {
    Code code{Kernel::of(ctx), address};
    Instruction i;
    uint32_t segment = 0;
    for (;;) {
        i.opcode = code.byte();
        if (code.at - address > 14) return {};
        if (i.opcode == 0x66) i.words = true;
        else if (i.opcode == 0x64) segment = ctx.fs_base;
        else if (i.opcode == 0x65) segment = ctx.gs_base;
        else if (i.opcode != 0x26 && i.opcode != 0x2E && i.opcode != 0x36 && i.opcode != 0x3E && i.opcode != 0xF0 && i.opcode != 0xF2 && i.opcode != 0xF3) break;
    }
    switch (i.opcode) {
    case 0xCC: case 0xCE: case 0xF1: case 0x9B: break;                          // int3, into, int1, fwait
    case 0xCD: case 0xD4: i.immediate = code.byte(); break;                     // int, aam
    case 0x62: case 0xF6: case 0xF7: case 0xFF: read_operand(ctx, code, i, segment); break;
    default: return {};
    }
    if (!code.good) return {};
    i.bytes = code.at - address;
    return i;
}

uint32_t fault_of(const Instruction& i, uint32_t status) {
    if (!i.bytes) return 0;
    switch (i.opcode) {
    case 0xF6: case 0xF7: return i.digit >= 6 && (status == kDivideByZero || status == kIntegerOverflow) ? status : 0;
    case 0xD4: return i.immediate == 0 && status == kDivideByZero ? status : 0;
    case 0xCC: return status == kBreakpoint ? status : 0;
    case 0x9B: return status >= kFloatDenormal && status <= kFloatUnderflow ? status : 0;
    // The machine hears only that these were interrupts.
    case 0xCE: return status == kPrivilegedInstruction || status == kIntegerOverflow ? kIntegerOverflow : 0;
    case 0x62: return i.in_memory && (status == kPrivilegedInstruction || status == kArrayBounds) ? kArrayBounds : 0;
    case 0xF1: return status == kPrivilegedInstruction || status == kSingleStep ? kSingleStep : 0;
    case 0xCD:
        if (i.immediate == 3) return status == kBreakpoint ? status : 0;
        return status == kPrivilegedInstruction ? i.immediate == 1 ? kSingleStep : status : 0;
    default: return 0;
    }
}

uint32_t repeat(X86Context& ctx, const Instruction& i) {
    const uint32_t width = i.opcode == 0xF6 ? 1 : i.words ? 2 : 4;
    if (i.in_memory && !Kernel::of(ctx).memory().mapped(i.address, i.opcode == 0x62 ? 2 * width : width)) return kAccessViolation;
    switch (i.opcode) {
    case 0xF6: return divide<uint8_t>(ctx, i);
    case 0xF7: return i.words ? divide<uint16_t>(ctx, i) : divide<uint32_t>(ctx, i);
    case 0x62: return i.words ? check_bounds<uint16_t>(ctx, i) : check_bounds<uint32_t>(ctx, i);
    case 0xCE: return ctx.eflags & x86::X86_OF ? kIntegerOverflow : 0;
    case 0x9B: return float_fault(ctx);
    case 0xD4: return kDivideByZero;                                            // by the number in the instruction: every time
    case 0xCC: return kBreakpoint;
    case 0xF1: return kSingleStep;
    default: return i.immediate == 3 ? uint32_t(kBreakpoint) : i.immediate == 1 ? uint32_t(kSingleStep) : uint32_t(kPrivilegedInstruction);
    }
}

}  // namespace nue::legacy::xbox::system::seh
