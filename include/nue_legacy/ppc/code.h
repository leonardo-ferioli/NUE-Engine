// The one header the recompiler's output includes, after its ppc_config.h. What a line of generated code may use is here and in the headers below it:
//
//   ppc_config.h (generated)   PPC_PROFILE_CELL | _GEKKO | _BROADWAY | _ESPRESSO, the options that change a macro (PPC_SLOW_ABOVE, ...)
//   context.h, memory.h        registers, memory, calls, hooks
//   float.h                    scalar floating point where the host's differs         altivec.h   vectors (Cell)      paired.h   paired singles (750 family)
//
// Compile it with clang and -fno-strict-aliasing -ffp-contract=off.
#pragma once
#ifndef PPC_CONFIG_H_INCLUDED
#error "the generated ppc_config.h comes before nue_legacy/ppc/code.h"
#endif
#include "nue_legacy/ppc/memory.h"
#include "nue_legacy/ppc/module.h"
#include "nue_legacy/ppc/resume.h"

namespace nue::legacy::ppc {
#if defined(PPC_PROFILE_CELL)
using PPCContext = PPCContextCell;
#elif defined(PPC_PROFILE_GEKKO) || defined(PPC_PROFILE_BROADWAY) || defined(PPC_PROFILE_ESPRESSO)
using PPCContext = PPCContext750;
#else
#error "ppc_config.h names no processor"
#endif
using PPCFunc = PPCFunctionOf<PPCContext>;
}  // namespace nue::legacy::ppc

#include "nue_legacy/ppc/float.h"
#if defined(PPC_PROFILE_CELL)
#include "nue_legacy/ppc/altivec.h"
#else
#include "nue_legacy/ppc/paired.h"
#endif

#define PPC_FUNC(name) void name([[maybe_unused]] ::nue::legacy::ppc::PPCContext& __restrict ctx, [[maybe_unused]] uint8_t* base)

// ---- calls
#define PPC_CALL_FUNC(name) name(ctx, base)                                                  // a function of this image or of one recompiled with it
#define PPC_CALL_INDIRECT_FUNC(address) ::nue::legacy::ppc::ppc_call(ctx, base, uint32_t(address))   // through the table: pointers, imports, host_functions
#define PPC_TAIL_CALL_FUNC(name) [[clang::musttail]] return name(ctx, base)                  // a jump to another function: the host's stack does not grow
#define PPC_TAIL_CALL_INDIRECT_FUNC(address)                                                                                                                          \
    do {                                                                                                                                                              \
        ctx.target = uint32_t(address);                                                                                                                               \
        [[clang::musttail]] return reinterpret_cast<::nue::legacy::ppc::PPCFunc*>(ctx.functions->find(ctx.target))(ctx, base);                                        \
    } while (0)
#define PPC_LINKED_TARGET(at) ::nue::legacy::ppc::ppc_linked_target(base, at)                // where the branch at `at` goes, read in guest memory: the game linked it

// ---- calls that return twice (save_context, restore_context: nue_legacy/ppc/resume.h). In a function with PPC_SAVE_CALL every register is in the context, and
// PPC_LEAVE_SAVES() comes before it returns or goes on in another function.
#define PPC_SAVE_CALL(call)                                                                                                                                           \
    do {                                                                                                                                                              \
        if (PPC_SETJMP(::nue::legacy::ppc::ppc_save(ctx, __builtin_frame_address(0))) == 0) { call; }                                                                 \
        else ::nue::legacy::ppc::ppc_resumed(ctx);                                                                                                                    \
    } while (0)
#define PPC_LEAVE_SAVES() ::nue::legacy::ppc::ppc_leave(ctx, __builtin_frame_address(0))
#define PPC_RESUME() ::nue::legacy::ppc::ppc_resume(ctx, ctx.r3.u32, ctx.r4.u32 ? ctx.r4.u32 : 1u)       // the whole of a restore_context function: longjmp(r3, r4)

// ---- what leaves the guest
#define PPC_SYSCALL() ctx.hooks->syscall(ctx, base)
#define PPC_MFTB() ctx.hooks->timebase(ctx)
#define PPC_MFSPR(n) ctx.hooks->mfspr(ctx, n)
#define PPC_MTSPR(n, v) ctx.hooks->mtspr(ctx, n, v)
#define PPC_MSR_CHANGED(old) ctx.hooks->msr_changed(ctx, base, old)
#define PPC_RFI() ctx.hooks->rfi(ctx, base)
#define PPC_TRAP(address) ctx.hooks->trap(ctx, address)
#define PPC_STOP(why, address, what) do { ctx.hooks->stop(ctx, ::nue::legacy::ppc::PPCStop::why, address, what); __builtin_unreachable(); } while (0)

// ---- places the bridge may ask to be called from
#define PPC_LOOP() do { if (--ctx.downcount <= 0) [[unlikely]] ctx.hooks->poll(ctx, base); } while (0)              // before a backward branch (poll_loops)
#define PPC_ENTER(function) do { if (__atomic_load_n(&ctx.attention, __ATOMIC_RELAXED)) [[unlikely]] ctx.hooks->enter(ctx, base, function); } while (0)  // first in a function (enter_hook)

// ---- stores to the write-gather pipe (gather_pipe): value is what the store would have written, as an unsigned integer
#define PPC_PIPE_U8(v) ::nue::legacy::ppc::ppc_pipe<uint8_t>(ctx, base, uint8_t(v))
#define PPC_PIPE_U16(v) ::nue::legacy::ppc::ppc_pipe<uint16_t>(ctx, base, uint16_t(v))
#define PPC_PIPE_U32(v) ::nue::legacy::ppc::ppc_pipe<uint32_t>(ctx, base, uint32_t(v))
#define PPC_PIPE_U64(v) ::nue::legacy::ppc::ppc_pipe<uint64_t>(ctx, base, uint64_t(v))
