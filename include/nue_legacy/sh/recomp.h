// Included by every file that nue_sh_recomp writes: the words that the generated code is written in.
//
// The generated `<name>.h` defines SH_PROFILE (::nue::legacy::sh::Profile::sh2 or sh4), then includes the console's header (the key `runtime_header` of the configuration), which defines SH_MEMORY and whatever
// it wants to answer itself, and then this file, which gives everything else its default. Every macro is under #ifndef or has no state, so a port can replace any of them from its own runtime header.
//
// A function, as the tool writes it:
//
//   SH_WEAK_FUNC(sub_8C010012) { SH_LEAVE_TO(sub_8C010012_original) }            the port replaces sub_X; sub_X_original stays callable
//   SH_FUNC(sub_8C010012_original) {
//       SH_ENTER(0x8C010012)
//       SH_STORE_U32(ctx.r[15] - 4u, ctx.pr); ctx.r[15] -= 4u;                   // 8C010012: sts.l pr,@-r15
//       ctx.r[1] = 0x8C01000Eu;                                                  // 8C010014: mov.l 0x8c010024,r1
//       {                                                                        // 8C010016: jsr @r1 ; mov #0,r1
//           const uint32_t target = ctx.r[1];
//           ctx.pr = 0x8C01001Au;
//           ctx.r[1] = 0u;
//           SH_CALL_EXPECTED(sub_8C01000E, 0x8C01000E, target, 0x8C01001A)
//       }
//   loc_8C01001A:
//       ...
//       { const uint32_t target = ctx.pr; SH_RETURN(target) }                    // 8C010020: rts ; nop      (the slot between the two)
//       SH_RESUME_BEGIN SH_RESUME_CASE(8C01001A) ... SH_RESUME_END               every label that can be entered: after calls, checkpoints, sleep, trapa, writes of SR and, on the SH-4, pref; heads of loops
//   }
//
// The order of a delayed jump: what decides it is read into a local (T, the register, PR), a call writes PR, the slot runs, then the jump uses the local. An instruction in a slot has no checkpoint behind it (the
// address after it is not where the program goes on): SH_SR_WRITTEN_SLOT, SH_PREF_SLOT.
//
// The table names sub_X, the function that a port may replace, for its labels too. A replacement that does not do all of the work itself passes on what is entered in the middle:
//   void sub_8C010012(Context& ctx, uint8_t* base) { if (ctx.pc != 0x8C010012) return sub_8C010012_original(ctx, base); ... }
#pragma once

#ifndef SH_PROFILE
#error "recomp.h is included by the header that nue_sh_recomp writes, which defines SH_PROFILE"
#endif

#include "nue_legacy/sh/exceptions.hpp"
#include "nue_legacy/sh/function_table.hpp"
#include "nue_legacy/sh/memory.hpp"
#include "nue_legacy/sh/ops/integer.hpp"
#include "nue_legacy/sh/ops/status.hpp"
#include "nue_legacy/sh/rounding.hpp"

using namespace nue::legacy::sh;            // generated files contain nothing but generated code

#ifndef SH_MEMORY
#define SH_MEMORY ::nue::legacy::sh::FlatMemory
#endif

// ---- functions
#define SH_PROTOTYPE(name) void name(::nue::legacy::sh::Context& __restrict ctx, uint8_t* base)
#define SH_DECLARE(name) extern "C" SH_PROTOTYPE(name);
#define SH_FUNC(name) extern "C" SH_PROTOTYPE(name)
#define SH_WEAK_FUNC(name) extern "C" __attribute__((weak, noinline)) SH_PROTOTYPE(name)

// ---- control
// Code can also be entered through another view of the memory (a cache routine that jumps past the cache): ctx.pc is then the address in that view. The bits of code_mask tell functions and labels apart, here as in
// the FunctionTable; everything that the code itself writes in ctx.pc and PR is the address it was translated at.
#define SH_ENTER(address) if (ctx.pc != uint32_t(address)) { if ((ctx.pc ^ uint32_t(address)) & SH_MEMORY::code_mask) goto resume; }
#define SH_EXPECT(address) if (ctx.pc != uint32_t(address)) [[unlikely]] goto resume;
#define SH_RESUME_BEGIN resume: switch (ctx.pc & SH_MEMORY::code_mask) {
#define SH_RESUME_CASE(hex) case 0x##hex##u & SH_MEMORY::code_mask: ++ctx.resumed; goto loc_##hex;
#define SH_RESUME_END default: return; }

#define SH_LOOKUP(target) (::nue::legacy::sh::lookup<SH_MEMORY::code_mask>(ctx, target))
// Around whatever goes to the host: its code runs in its own floating point mode (rounding.hpp). Host functions behind a call do it themselves (abi.hpp).
#define SH_HOST(call) { leave_guest(ctx); call; enter_guest(ctx); }
// A jump to another function takes the place of this one, in a debug build too: programs that only ever jump must not use up the host's stack. A generated function has no object with a destructor.
#if defined(__clang__)
#define SH_LEAVE_TO(function) [[clang::musttail]] return function(ctx, base);
#else
#define SH_LEAVE_TO(function) { function(ctx, base); return; }
#endif
#define SH_CALL(function, target, back) { ctx.pc = uint32_t(target); function(ctx, base); SH_EXPECT(back) }                                                   // bsr
#define SH_CALL_INDIRECT(target, back) { const uint32_t to_ = (target); ctx.pc = to_; SH_LOOKUP(to_)(ctx, base); SH_EXPECT(back) }                             // jsr, bsrf
// The analysis followed the register to a constant. A wrong guess costs a lookup, never a wrong call.
#define SH_CALL_EXPECTED(function, expected, target, back) \
    { const uint32_t to_ = (target); ctx.pc = to_; if (to_ == uint32_t(expected)) [[likely]] function(ctx, base); else SH_LOOKUP(to_)(ctx, base); SH_EXPECT(back) }
#define SH_TAIL_CALL(function, target) { ctx.pc = uint32_t(target); SH_LEAVE_TO(function) }                                                                   // bra to another function
// jmp, braf. Where no function begins it may be a return that the program wrote by hand: a label of this function or of a caller. The frames look for it, as after any call, and FunctionTable::run asks the host about what is left;
// asked from here, the host would enter the label on top of the frame that waits for it, once more for every turn of a loop. A loop can be closed like this, so the time is looked at too.
#define SH_JUMP_INDIRECT(target) \
    { const uint32_t to_ = (target); ctx.pc = to_; ::nue::legacy::sh::Function* const function_ = SH_LOOKUP(to_); \
      if (function_ == &::nue::legacy::sh::missing_function) [[unlikely]] { if (ctx.cycles >= ctx.yield_at) SH_HOST(ctx.host->checkpoint(ctx, base)) goto resume; } \
      SH_LEAVE_TO(function_) }
#define SH_RETURN(target) { ctx.pc = (target); return; }                                                                                                     // rts, rte
#define SH_LEAVE_EXCEPTION() (::nue::legacy::sh::leave_exception<SH_PROFILE, SH_MEMORY>(ctx, base))                                                            // rte, before its slot

// Taken before a jump backwards and at the start of a function that calls or loops, with the cost of the code since the last one; `at` is the label it goes on from. In the output only when the configuration
// asks for checkpoints.
#ifndef SH_CHECKPOINT
#define SH_CHECKPOINT(at, cost) if ((ctx.cycles += (cost)) >= ctx.yield_at) [[unlikely]] { ctx.pc = uint32_t(at); SH_HOST(ctx.host->checkpoint(ctx, base)) SH_EXPECT(at) }
#endif
// The same for a loop that only looks at memory again: nothing it sees can change before the next event, so the time goes there at once.
#ifndef SH_IDLE
#define SH_IDLE(at, cost) { if (ctx.cycles < ctx.yield_at) ctx.cycles = ctx.yield_at; SH_CHECKPOINT(at, cost) }
#endif
// After `ldc Rm,SR`, `ldc.l @Rm+,SR`: an interrupt that was waiting may be taken here.
#ifndef SH_SR_WRITTEN
#define SH_SR_WRITTEN(at) { ctx.pc = uint32_t(at); SH_HOST(ctx.host->checkpoint(ctx, base)) SH_EXPECT(at) }
// In a delay slot (`rts ; ldc r0,sr` is how a program ends its critical sections): the next checkpoint looks, wherever that is.
#define SH_SR_WRITTEN_SLOT() (ctx.yield_at = 0);
#endif

// ---- memory: any address; an address known to be plain memory; a function that uses the store queues or the cache as memory
#ifndef SH_LOAD
#define SH_LOAD(T, address) (::nue::legacy::sh::load<SH_MEMORY, T>(ctx, base, (address)))
#define SH_STORE(T, address, value) (::nue::legacy::sh::store<SH_MEMORY, T>(ctx, base, (address), T(value)))
#define SH_RAM_LOAD(T, address) (::nue::legacy::sh::load_memory<SH_MEMORY, T>(base, (address)))
#define SH_RAM_STORE(T, address, value) (::nue::legacy::sh::store_memory<SH_MEMORY, T>(base, (address), T(value)))
#define SH_INNER_LOAD(T, address) (::nue::legacy::sh::load_inner<SH_MEMORY, T>(ctx, base, (address)))
#define SH_INNER_STORE(T, address, value) (::nue::legacy::sh::store_inner<SH_MEMORY, T>(ctx, base, (address), T(value)))
#endif
#define SH_LOAD_U8(a) SH_LOAD(uint8_t, a)
#define SH_LOAD_U16(a) SH_LOAD(uint16_t, a)
#define SH_LOAD_U32(a) SH_LOAD(uint32_t, a)
#define SH_STORE_U8(a, v) SH_STORE(uint8_t, a, v)
#define SH_STORE_U16(a, v) SH_STORE(uint16_t, a, v)
#define SH_STORE_U32(a, v) SH_STORE(uint32_t, a, v)
#define SH_RAM_LOAD_U8(a) SH_RAM_LOAD(uint8_t, a)
#define SH_RAM_LOAD_U16(a) SH_RAM_LOAD(uint16_t, a)
#define SH_RAM_LOAD_U32(a) SH_RAM_LOAD(uint32_t, a)
#define SH_RAM_STORE_U8(a, v) SH_RAM_STORE(uint8_t, a, v)
#define SH_RAM_STORE_U16(a, v) SH_RAM_STORE(uint16_t, a, v)
#define SH_RAM_STORE_U32(a, v) SH_RAM_STORE(uint32_t, a, v)
#define SH_INNER_LOAD_U8(a) SH_INNER_LOAD(uint8_t, a)
#define SH_INNER_LOAD_U16(a) SH_INNER_LOAD(uint16_t, a)
#define SH_INNER_LOAD_U32(a) SH_INNER_LOAD(uint32_t, a)
#define SH_INNER_STORE_U8(a, v) SH_INNER_STORE(uint8_t, a, v)
#define SH_INNER_STORE_U16(a, v) SH_INNER_STORE(uint16_t, a, v)
#define SH_INNER_STORE_U32(a, v) SH_INNER_STORE(uint32_t, a, v)
#define SH_TAS(a) (::nue::legacy::sh::test_and_set<SH_MEMORY>(ctx, base, (a)))

// ---- status registers
#define SH_READ_SR() (ops::status::read_sr(ctx))
#define SH_WRITE_SR(value) (ops::status::write_sr<SH_PROFILE>(ctx, (value)))
#define SH_WRITE_FPSCR(value) (ops::status::write_fpscr(ctx, (value)))

// ---- system. `next` is the address after the instruction
#define SH_TRAPA(at, number, next) { ctx.pc = uint32_t(next); SH_HOST(ctx.host->trapa(ctx, base, uint32_t(at), (number))) \
    if (ctx.pc != uint32_t(next)) SH_LOOKUP(ctx.pc)(ctx, base); SH_EXPECT(next) }                                                                              // the guest's handler, when the host entered it
#define SH_SLEEP(next) { ctx.pc = uint32_t(next); SH_HOST(ctx.host->sleep(ctx, base)) SH_EXPECT(next) }
// `pref` sends a store queue when the address is in theirs. What was sent can raise an interrupt at once (it ended a list), and programs depend on its handler running before the next transfer: so there is a
// checkpoint behind it.
#ifndef SH_PREF
#define SH_PREF(address, next) { const uint32_t to_ = (address); if ((to_ & 0xFC000000u) == 0xE0000000u) [[unlikely]] { SH_HOST(ctx.host->prefetch(ctx, base, to_)) SH_CHECKPOINT(next, 0) } }
#define SH_PREF_SLOT(address) { const uint32_t to_ = (address); if ((to_ & 0xFC000000u) == 0xE0000000u) [[unlikely]] SH_HOST(ctx.host->prefetch(ctx, base, to_)) }
#endif
#ifndef SH_CACHE
#define SH_CACHE(address, op) (ctx.host->cache(ctx, (address), ::nue::legacy::sh::CacheOp::op))
#endif

// ---- what could not be translated: in the output only with allow_unresolved
#ifndef SH_UNIMPLEMENTED
#define SH_UNIMPLEMENTED(at, what) (ctx.host->unimplemented(ctx, uint32_t(at), (what)))
#endif
// A jump table's target that is none of the table's entries: the guest's own check excludes it, or the analysis was wrong. It is an ordinary jump then.
#ifndef SH_SWITCH_MISS
#define SH_SWITCH_MISS(at, target) SH_JUMP_INDIRECT(target)
#endif
