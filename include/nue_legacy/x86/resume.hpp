// Control that does not nest: an __except block, a C++ catch block's continuation, longjmp. All end in one operation: go on at guest address T in the activation that
// owns it, and forget the host frames below it.
//
// The analysis finds the places (scope tables, FuncInfo, the instruction after a call of setjmp) and makes each one a function of its own that holds everything
// reachable from it, listed in the table as kFunctionResume. A call or jump to one throws X86Resume. A function that owns such places wraps its body in `try`,
// recognises its own (X86Activation::owns) and hands over to x86_resume, which runs the place's function outside the handler and loops: the code there may throw to the
// same activation again, and a title that lives in a longjmp loop must not eat the host's stack.
//
//   X86_FUNC(game_00123450) {
//       const X86Activation self{ctx.esp.u32};
//       X86Resume resume;
//       try { ...body, every way out is `return`... }
//       catch (const X86Resume& e) { if ((e.target != 0x00123498u) || !self.owns(e)) throw; resume = e; }
//       x86_resume(ctx, base, resume, self);
//   }
//
// Whose exception is it, when a function called itself? For __except and catch: `ebp` at the throw is the target's frame, and it lies just below the stack pointer
// that activation was entered with; a deeper activation was entered lower. For longjmp no register is safe, so each direct call of a setjmp notes the activation next
// to the return address and stack pointer that longjmp will restore.
#pragma once
#include "nue_legacy/x86/context.h"

namespace nue::legacy::x86 {

struct X86Activation;

struct X86Resume {
    uint32_t target = 0;                        // where to go on
    uint32_t frame = 0;                         // ebp at the throw
    const X86Activation* owner = nullptr;       // longjmp only
    X86Reg r[8] = {};                           // the registers at the throw: host frames in between may change the context while they unwind
};

struct X86Activation {
    uint32_t entry_esp;                         // points at the return address
    bool owns(const X86Resume& e) const { return e.owner ? e.owner == this : e.frame < entry_esp; }
};

// Runs the function at r.target with the registers of `r`, again for every X86Resume that this activation owns. Returns when the guest's function returned.
void x86_resume(X86Context& ctx, uint8_t* base, X86Resume r, const X86Activation& self);

// Before a direct call of a setjmp: longjmp will ask to go on at `return_address` with esp as it is after the call returned.
void x86_note_setjmp(X86Context& ctx, uint32_t return_address, uint32_t esp_after, const X86Activation& self);
void x86_forget_setjmps(X86Context& ctx);       // when a guest thread ends

}  // namespace nue::legacy::x86
