// Calls that return twice: setjmp, and OSSaveContext of GameCube and Wii. The recompiler knows their addresses (save_context in its configuration, and the ones
// that go back there in restore_context). Around each call of a save_context function the generated code keeps a copy of the context and a place of the host's
// stack, both under the guest address in r3 (the jmp_buf, the OSContext), and then makes the call, which returns 0 as on the console.
//
// Going back: a restore_context function that the recompiler translates (longjmp) becomes ppc_resume(ctx, r3, r4). One that the port replaces (host_functions:
// OSLoadContext, whose other half is a switch of fibers) calls ppc_resume itself, once the fiber that made the save is the running one:
//
//   uint32_t save(PPCContext750& ctx, uint32_t context) { remember(context, running_fiber); return 0; }
//   void load(PPCContext750& ctx, uint32_t context) {
//       if (!ppc_can_resume(context)) return start_a_new_thread(ctx, context);
//       switch_to(fiber_of(context));                       // comes back here, on this fiber, when somebody loads one of its contexts
//       ppc_resume(ctx, the_context_that_was_loaded);
//   }
//
// A save ends when the function that made the call returns, or when another one is made under the same address.
#pragma once
#include "nue_legacy/ppc/context.h"

#include <csetjmp>

namespace nue::legacy::ppc {

// Goes back to the last save under that address, on the running stack: the call returns there once more, now with `result` (1, or what longjmp was given). Every
// register, the floating-point ones and the GQRs too, is what it was at the call, or what the bridge wrote into ppc_saved_context(). What belongs to the machine
// and not to the thread (functions, hooks, host, downcount, attention, the gather pipe) stays as it is now, and a reservation is lost. Stops the program with a
// text when there is no such save. The caller must be on the stack that made it, and no host function in between may need its destructors to run.
[[noreturn]] void ppc_resume(PPCContext750& ctx, uint32_t guest_context_address, uint32_t result = 1);
[[noreturn]] void ppc_resume(PPCContextCell& ctx, uint32_t guest_context_address, uint32_t result = 1);

// Whether there is a save under that address whose function has not returned.
bool ppc_can_resume(uint32_t guest_context_address);                                    // of the 750 family
bool ppc_can_resume(const PPCContextCell& ctx, uint32_t guest_context_address);
inline bool ppc_can_resume(const PPCContext750&, uint32_t guest_context_address) { return ppc_can_resume(guest_context_address); }

// The registers ppc_resume will bring back; null without a save. For a bridge whose guest may write to its own OSContext between the save and the load.
PPCContext750* ppc_saved_context(uint32_t guest_context_address);
PPCContextCell* ppc_saved_context(const PPCContextCell& ctx, uint32_t guest_context_address);
inline PPCContext750* ppc_saved_context(const PPCContext750&, uint32_t guest_context_address) { return ppc_saved_context(guest_context_address); }

// The stack of that save is gone (its fiber was destroyed): nothing goes back there any more.
void ppc_forget(uint32_t guest_context_address);
void ppc_forget(const PPCContextCell& ctx, uint32_t guest_context_address);
inline void ppc_forget(const PPCContext750&, uint32_t guest_context_address) { ppc_forget(guest_context_address); }

// ---- for the generated code, through the macros of code.h
std::jmp_buf& ppc_save(PPCContext750& ctx, const void* frame);                          // copies the context, under ctx.r3
std::jmp_buf& ppc_save(PPCContextCell& ctx, const void* frame);
void ppc_resumed(PPCContext750& ctx);                                                   // the second return: the registers back into the context
void ppc_resumed(PPCContextCell& ctx);
void ppc_leave(const PPCContext750& ctx, const void* frame);                            // the function whose frame this is returns
void ppc_leave(const PPCContextCell& ctx, const void* frame);

}  // namespace nue::legacy::ppc

// _setjmp keeps no signal mask, which setjmp does on some systems, with a system call each time. Windows has one kind only.
#if defined(_WIN32)
#define PPC_SETJMP(place) setjmp(place)
#define PPC_LONGJMP(place, value) longjmp(place, value)
#else
#define PPC_SETJMP(place) _setjmp(place)
#define PPC_LONGJMP(place, value) _longjmp(place, value)
#endif
