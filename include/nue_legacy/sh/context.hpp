// What a SuperH processor is while recompiled code runs on it: its registers, its time, and the pointers through which its code reaches everything else.
//
// A recompiled function is `void f(Context& ctx, uint8_t* base)`: `ctx` is one processor (the Saturn has two), `base` the host address of guest address 0 (memory.hpp). It finds other functions through
// `ctx.code` (function_table.hpp) and leaves the guest through `ctx.host`, the console's bridge.
//
// The program counter. Generated code keeps `ctx.pc` only at the places where control changes hands:
//   - whoever calls stores the address it calls in ctx.pc first;
//   - a guest function that returns (`rts`, `rte`) stores the address it goes to there, and so does a host function (abi.hpp);
//   - after a call the code compares ctx.pc with the address it expected. If it differs (a return that skips a level, longjmp, an `rte` to another task, a scheduler that switched stacks), the function looks
//     for that address among its own labels and, when it is not one of them, returns to its caller. FunctionTable::run carries on with what is left.
// So a function can also be entered in the middle: it is called with ctx.pc at one of its labels. All state of the guest is in `ctx` and in guest memory, and a host frame holds nothing but a guess of where its
// callee comes back: a frame that is skipped, left over or entered twice does no harm. That is why neither the tasks that a game switches between nor the Saturn's second processor need a host stack of their own.
#pragma once

#include "nue_legacy/sh/profile.hpp"

#include <cstddef>
#include <cstdint>

namespace nue::legacy::sh {

struct Context;
class Host;                                                      // host.hpp
using Function = void(Context& ctx, uint8_t* base);
using CodePage = Function**;                                     // points at 2048 slots, one for each instruction of 4 KiB of guest code

// An address that no program has: ctx.pc gets it when a processor is stopped in the middle of its code (park, below). Every frame returns, FunctionTable::run too.
inline constexpr uint32_t kParked = 0xFFFFFFFEu;

struct alignas(64) Context {
    // ---- both processors
    uint32_t r[16] = {};                                         // the active bank. r[15] is the stack pointer
    uint32_t pc = 0, pr = 0;
    uint32_t gbr = 0, vbr = 0;
    uint32_t mach = 0, macl = 0;
    uint32_t t = 0, s = 0, q = 0, m = 0;                         // 0 or 1 each
    uint32_t sr = kSrMask;                                       // the status register without T, S, Q and M (ops/status.hpp reads and writes the whole of it)
    uint32_t resumed = 0;                                        // counts the functions that were entered at one of their labels and knew it (FunctionTable::enter)
    // Time, in cycles of this processor. Generated code adds the cost of each piece of code to `cycles` and calls Host::checkpoint when it has reached `yield_at` (machine::Clock::follow).
    uint64_t cycles = 0, yield_at = 0;
    const CodePage* code = nullptr;                              // FunctionTable::attach
    Host* host = nullptr;                                        // the bridge
    void* const* services = nullptr;                             // objects of the console's modules, by the numbers of its own `Service` enumeration (service<T>())
    uint32_t cpu = 0;                                            // Saturn: 0 master, 1 slave
    uint32_t nesting = 0;                                        // host functions that are waiting for a guest function (call_guest): the processor cannot be parked
    uint32_t parked = 0;                                         // where it goes on, while pc is kParked

    // ---- SH-4 only
    uint32_t ssr = 0, spc = 0, sgr = 0, dbr = 0;
    uint32_t bank[8] = {};                                       // the r0 to r7 that are not active
    uint32_t fpscr = 0, fpul = 0;                                // fpscr 0 is also what a processor without floating point has: the host's usual mode
    // Bit patterns, not floats: a move must not change a signalling NaN, and half of a pair is no float at all. DRn is fr[n] (high word) with fr[n + 1].
    alignas(16) uint32_t fr[16] = {};                            // the active bank
    alignas(16) uint32_t xf[16] = {};                            // the other one: XDn, and XMTRX in column order
    alignas(32) uint32_t sq[16] = {};                            // the two store queues
    uint8_t* scratch = nullptr;                                  // the operand cache used as 8 KiB of memory (Dreamcast's bridge), null while it is not
};

// Stops the processor at the checkpoint it is in (Host::checkpoint, with ctx.pc at the label): its code returns to whoever runs it. unpark() before it runs again. Not while `nesting` is above 0.
inline void park(Context& ctx) { ctx.parked = ctx.pc; ctx.pc = kParked; }
inline void unpark(Context& ctx) { if (ctx.pc == kParked) ctx.pc = ctx.parked; }

template <class T> inline T& service(Context& ctx, unsigned number) { return *static_cast<T*>(ctx.services[number]); }

}  // namespace nue::legacy::sh
