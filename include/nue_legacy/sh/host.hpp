// The way out of the guest: everything recompiled code cannot do by itself, as one interface that the console's bridge implements.
//
// Every function runs on the host thread of the guest, with the guest's registers in `ctx`, and may change them. `pc` is the address of the instruction. When a function of the group "control", or trapa, is called
// the generated code has already put the address of what comes next in ctx.pc; a function that sends the processor somewhere else (an interrupt, a trap, a task switch) stores that address there, and the generated
// code goes where it says. During the others (memory, prefetch, cache) ctx.pc is an old value and nobody looks at it afterwards: what they make urgent asks for attention (machine::Clock) and is taken at the next
// checkpoint, which after a store queue was sent is the next thing that happens.
//
// `read` and `write` are called with the guest's floating point mode (rounding.hpp) and, as everything here, see ctx.cycles up to date to the last checkpoint. The others run in the host's usual mode.
#pragma once

#include "nue_legacy/machine/fatal.hpp"
#include "nue_legacy/sh/context.hpp"

namespace nue::legacy::sh {

using machine::fatal;

enum class CacheOp : uint8_t { invalidate, purge, write_back };                      // ocbi, ocbp, ocbwb

class Host {
public:
    virtual ~Host() = default;

    // ---- control
    // Runs guest code from ctx.pc until it reaches the address `until`, or the processor is parked (FunctionTable::run on the console's table).
    virtual void run(Context& ctx, uint8_t* base, uint32_t until) = 0;
    // A call or jump to ctx.pc, where no function begins. A bridge first tries FunctionTable::enter (the address may be a label inside a function: a `jmp` to a return address taken from the stack), then
    // what it knows about code that arrived in memory; by default the program stops with the address.
    virtual void missing(Context& ctx, uint8_t* base) { (void)base; fatal("sh: call to %08X, where there is no recompiled code (pr %08X)", ctx.pc, ctx.pr); }
    // Time is up (ctx.cycles >= ctx.yield_at), or the status register was written. ctx.pc is the address of the label the code is about to go on from. Run what is due, deliver an interrupt (exceptions.hpp:
    // enter it and call the handler once), switch processors (park).
    virtual void checkpoint(Context& ctx, uint8_t* base) = 0;
    // `sleep`: nothing runs until an interrupt is accepted. Moves time to it and delivers it.
    virtual void sleep(Context& ctx, uint8_t* base) = 0;

    // ---- exceptions the program asks for
    // `trapa #number`. A console that does not answer it itself enters the guest's handler: enter_trap (exceptions.hpp).
    virtual void trapa(Context& ctx, uint8_t* base, uint32_t pc, unsigned number) { (void)ctx; (void)base; fatal("sh: trapa #%u at %08X, and nobody answers it", number, pc); }

    // ---- memory: an address that is not plain memory where the generated code looks for it (memory.hpp): another view of it, a device, a store queue. `bytes` is 1, 2, 4 or 8 (a pair of floating point
    // registers: the first register in the high half, whatever the byte order)
    virtual uint64_t read(Context& ctx, uint32_t address, unsigned bytes) = 0;
    virtual void write(Context& ctx, uint32_t address, uint64_t value, unsigned bytes) = 0;
    // `pref` with an address in 0xE0000000-0xE3FFFFFF: the Dreamcast sends a store queue. Any other `pref` is only a hint and does not come here.
    virtual void prefetch(Context& ctx, uint8_t* base, uint32_t address) { (void)ctx; (void)base; (void)address; }
    // Cache instructions change no data here. They are one of the few signs that a program has just written code.
    virtual void cache(Context& ctx, uint32_t address, CacheOp op) { (void)ctx; (void)address; (void)op; }

    // ---- what the recompiler could not translate and was told to let pass (allow_unresolved)
    virtual void unimplemented(Context& ctx, uint32_t pc, const char* what) { (void)ctx; fatal("sh: %s at %08X was not translated", what, pc); }
};

// What an empty slot of a FunctionTable holds.
inline void missing_function(Context& ctx, uint8_t* base) { ctx.host->missing(ctx, base); }

}  // namespace nue::legacy::sh
