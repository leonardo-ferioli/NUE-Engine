// What a guest thread of a MIPS console is while it runs: its registers, and the pointers through which its code reaches everything else.
//
// A recompiled function is `void f(Context& ctx, uint8_t* base)`: `ctx` belongs to one guest thread, `base` is the host address of guest address 0 (after the console's
// fold, memory.hpp). It finds other functions through `ctx.code` (function_table.hpp) and leaves the guest through `ctx.host`, the console's bridge.
//
// The program counter. Generated code keeps `ctx.pc` only at the places where control changes hands:
//   - whoever calls stores the address it calls in ctx.pc first;
//   - a guest function that returns (`jr ra`) stores the address in ra there, and so does a host function (abi.hpp);
//   - after a call, code made with `checked_returns` compares ctx.pc with the address it expected. If it differs (longjmp, a return from an interrupt, a coroutine), the
//     function looks for that address among its own labels and, when it is not one of them, returns to its caller. FunctionTable::run carries on with what is left.
// That is why a function made with checked_returns can also be entered in the middle: it is called with ctx.pc at the label.
#pragma once

#include "nue_legacy/mips/profile.hpp"
#include "nue_legacy/mips/registers.hpp"

#include <cstddef>
#include <cstdint>

namespace nue::legacy::mips {

template <class Context> class Host;                                    // host.hpp
template <class Context> using Function = void(Context& ctx, uint8_t* base);
template <class Context> using CodePage = Function<Context>**;          // points at 1024 slots, one for each instruction of 4 KiB of guest code

// The guest time that is left before somebody has something to do (clock.hpp). Generated code takes the cost of each piece of code from `left` where the configuration asks
// for checkpoints, and calls Host::checkpoint when it goes below zero. The present time is `end - left`.
struct Slice {
    int64_t left = INT64_MAX;
    uint64_t end = uint64_t(INT64_MAX);
};

template <class Derived> struct ContextBase {
    uint32_t pc = 0;
    uint32_t resumed = 0;                        // counts the functions that were entered at one of their labels and knew it (FunctionTable::enter)
    const CodePage<Derived>* code = nullptr;     // FunctionTable::attach
    Host<Derived>* host = nullptr;               // the bridge
    Slice* slice = nullptr;                      // Clock::attach
    void* const* services = nullptr;             // objects of the console's modules, by the numbers of its own `Service` enumeration (service<T>())
    void* thread = nullptr;                      // the system layer's object for this guest thread
};

// PlayStation (r3000a) and the PlayStation 2's I/O processor (iop).
struct alignas(64) R3000Context : ContextBase<R3000Context> {
    using Gpr = Reg32;
    Reg32 r[32] = {};                            // r[0] stays 0: nothing ever writes it
    Reg32 hi = {}, lo = {};
    uint32_t cop0_status = 0, cop0_cause = 0, cop0_epc = 0;
    uint32_t cop2_data[32] = {}, cop2_control[32] = {};      // the geometry engine (nue_legacy/ps1/gte/gte.hpp); unused by iop
};

// Nintendo 64.
struct alignas(64) Vr4300Context : ContextBase<Vr4300Context> {
    using Gpr = Reg64;
    Reg64 r[32] = {};
    Reg64 hi = {}, lo = {};
    Fpr64 f[32] = {};                            // fr = 0: a double lives in an even register, and the odd single after it is its high half
    uint32_t fcr31 = 0;                          // condition bit 23, rounding mode bits 0-1
    uint32_t cop0_status = 0;                    // as the guest sees it; bit 26 is `fr`
    uint8_t fr = 0;
    uint8_t ll_bit = 0;
};

// PlayStation 2's Emotion Engine.
struct alignas(64) R5900Context : ContextBase<R5900Context> {
    using Gpr = Reg128;
    Reg128 r[32] = {};
    Reg128 hi = {}, lo = {};                     // bits 64-127 are HI1 and LO1
    Fpr32 f[32] = {};
    Fpr32 acc = {};
    uint32_t fcr31 = 0;                          // without the bits that always read as 1 (0x01000001)
    uint32_t sa = 0;                             // shift amount of qfsrv, in bytes
    uint32_t cop0_status = 0x00010001;           // interrupts on, as the kernel starts a program
    // Vector unit 0 as coprocessor 2 sees it. The unit itself (src/legacy/ps2/vu) runs its programs on this same state.
    Vec4 vf[32] = {};                            // vf[0] is kept at (0, 0, 0, 1) by whoever makes the context
    Vec4 vacc = {};
    uint16_t vi[16] = {};
    uint32_t vu_status = 0, vu_mac = 0, vu_clip = 0;
    uint32_t vu_r = 0x3F800000;
    Fpr32 vu_i = {}, vu_q = {}, vu_p = {};
    uint32_t vu_cmsar0 = 0, vu_fbrst = 0, vu_tpc = 0;
    // The accumulators remember that the last instruction that wrote them went over the largest number: multiplications that add to them go on from there (ops/ee_float.hpp). vacc: bit 3 is lane x .. bit 0 lane w.
    uint8_t acc_over = 0, vacc_over = 0;
};

// PSP.
struct alignas(64) AllegrexContext : ContextBase<AllegrexContext> {
    using Gpr = Reg32;
    Reg32 r[32] = {};
    Reg32 hi = {}, lo = {};
    Fpr32 f[32] = {};
    uint32_t fcr31 = 0;
    uint32_t ll_bit = 0;
    alignas(16) float v[128] = {};               // the VFPU: v[matrix * 16 + column * 4 + row]
    uint32_t vfpu_control[16] = {};              // 0 SPFX, 1 TPFX, 2 DPFX, 3 CC, 4 INF4, 7 REV, 8-15 RCX0-RCX7
};

template <class T, class Context> inline T& service(Context& ctx, unsigned number) { return *static_cast<T*>(ctx.services[number]); }

}  // namespace nue::legacy::mips
