// The way out of the guest: everything recompiled code cannot do by itself, as one interface that the console's bridge implements.
//
// Every function runs on the guest thread that owns `ctx`, with the guest's registers in it, and may change them. `pc` is the address of the instruction. A function that
// moves the thread somewhere else (a return from an exception, a jump into another program) stores the address in ctx.pc before it returns; the others leave ctx.pc alone:
// the generated code has already put the address of what comes next there.
#pragma once

#include "nue_legacy/mips/context.hpp"

namespace nue::legacy::mips {

// Something the layers cannot go on from. The text goes to NUE's log and to stderr, then to the handler, which must not return (if it does, or there is none, the process
// is aborted). Tests install one that ends the test with a readable line.
using FatalHandler = void (*)(const char* text);
void set_fatal_handler(FatalHandler handler);
[[noreturn]] void fatal(const char* format, ...);

template <class Context> class Host {
public:
    virtual ~Host() = default;

    // ---- control
    // Runs guest code from ctx.pc until it reaches the address `until` (FunctionTable::run on the console's table).
    virtual void run(Context& ctx, uint8_t* base, uint32_t until) = 0;
    // A call or jump to ctx.pc, where no function begins. A bridge first tries FunctionTable::enter (the address may be a label inside a function), then what it knows about code that arrived in memory; by
    // default the program stops with the address. It runs in the guest's rounding mode, like generated code (rounding.hpp).
    virtual void missing(Context& ctx, uint8_t* base) { (void)base; fatal("mips: call to %08X, where there is no recompiled code (from %08X)", ctx.pc, lo32(ctx.r[31])); }
    // The slice is used up (ctx.slice->left < 0). ctx.pc is the address of the label the code is about to go on from. Deliver interrupts and switch threads here.
    virtual void checkpoint(Context& ctx, uint8_t* base) = 0;

    // ---- exceptions the program asks for
    virtual void syscall(Context& ctx, uint8_t* base, uint32_t pc, uint32_t code) { (void)ctx; (void)base; fatal("mips: syscall %05X at %08X, and nobody answers it", code, pc); }
    virtual void breakpoint(Context& ctx, uint8_t* base, uint32_t pc, uint32_t code) { (void)ctx; (void)base; fatal("mips: break %05X at %08X", code, pc); }
    virtual void trap(Context& ctx, uint8_t* base, uint32_t pc) { (void)ctx; (void)base; fatal("mips: trap at %08X", pc); }
    virtual void overflow(Context& ctx, uint8_t* base, uint32_t pc) { (void)ctx; (void)base; fatal("mips: integer overflow at %08X", pc); }

    // ---- coprocessor 0: `mfc0`, `mtc0` and their 64-bit forms by register number; `cop0` is any other operation (rfe, eret, ei, di, tlb*) with its whole word. Register 32 does not exist on the processors: a read
    // of it is `bc0f` or `bc0t` asking for the condition line, in bit 0
    virtual uint64_t cop0_read(Context& ctx, unsigned reg) { (void)ctx; fatal("mips: read of coprocessor 0 register %u", reg); }
    virtual void cop0_write(Context& ctx, unsigned reg, uint64_t value) { (void)ctx; fatal("mips: write of %llX to coprocessor 0 register %u", static_cast<unsigned long long>(value), reg); }
    virtual void cop0(Context& ctx, uint8_t* base, uint32_t pc, uint32_t word) { (void)ctx; (void)base; fatal("mips: coprocessor 0 operation %08X at %08X", word, pc); }

    // ---- coprocessor 2, for what the generated code does not do inline: a command of the PlayStation's geometry engine when the console's header does not bind it, and
    // on the PlayStation 2 `vcallms` (value = address of the program in VU0's memory), `ctc2` to a control register with effects, and the waits of the `.i` forms
    // `read_unit1`, `write_unit1`: vector unit 0 sees the registers of unit 1 from address 0x4000 of its data memory on, and macro mode can load and store there (vlqi, vsqi, ...). `reg` counts 32-bit lanes from
    // there: vf[reg / 4] for the first 128, then the integer and control registers, 4 lanes apart
    enum class Cop2 : uint8_t { command, start_program, write_control, read_control, wait, read_unit1, write_unit1 };
    virtual uint64_t cop2(Context& ctx, uint8_t* base, uint32_t pc, Cop2 what, uint32_t reg, uint64_t value) {
        (void)ctx; (void)base; (void)what; (void)reg; (void)value;
        fatal("mips: coprocessor 2 operation at %08X, and nobody answers it", pc);
    }

    // ---- device registers: an access whose address the console's Memory says is a device (memory.hpp). `bytes` is 1, 2, 4 or 8; 16 goes through the two below
    virtual uint64_t device_read(Context& ctx, uint32_t address, unsigned bytes) { (void)bytes; fatal("mips: read of device register %08X (ra %08X)", address, lo32(ctx.r[31])); }
    virtual void device_write(Context& ctx, uint32_t address, uint64_t value, unsigned bytes) {
        (void)bytes;
        fatal("mips: write of %llX to device register %08X (ra %08X)", static_cast<unsigned long long>(value), address, lo32(ctx.r[31]));
    }
    virtual Reg128 device_read128(Context& ctx, uint32_t address) {
        Reg128 v = {};
        v.u64[0] = device_read(ctx, address, 8);
        v.u64[1] = device_read(ctx, address + 8, 8);
        return v;
    }
    virtual void device_write128(Context& ctx, uint32_t address, const Reg128& v) { device_write(ctx, address, v.u64[0], 8); device_write(ctx, address + 8, v.u64[1], 8); }

    // ---- what the recompiler could not translate and was told to let pass (allow_unresolved)
    virtual void unimplemented(Context& ctx, uint32_t pc, const char* what) { (void)ctx; fatal("mips: %s at %08X was not translated", what, pc); }
};

// What an empty slot of a FunctionTable holds.
template <class Context> inline void missing_function(Context& ctx, uint8_t* base) { ctx.host->missing(ctx, base); }

}  // namespace nue::legacy::mips
