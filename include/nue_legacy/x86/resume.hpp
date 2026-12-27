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
//
// A catch or __finally block is a function that is called with the frame of another one in ebp. A try inside it has its places in that frame too, but it is the block
// that goes on there: `X86Activation self{ctx.esp.u32, ctx.ebp.u32, places}`.
//
// The function of a place never catches: the x86_resume that runs it does, for the activation it is a part of. Code there that calls setjmp notes it for that activation
// (x86_resumed). If each round of `for (;;) if (setjmp(b) == 0) work();` had an activation of its own, the host's stack would grow with the rounds.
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
    uint32_t frame = 0;                         // of a block that runs in another function's frame: that frame, and the block's own places, up to a 0
    const uint32_t* places = nullptr;

    bool owns(const X86Resume& e) const {
        if (e.owner) return e.owner == this;
        if (!places) return e.frame < entry_esp;
        if (e.frame != frame) return false;
        for (const uint32_t* p = places; *p; ++p) if (*p == e.target) return true;
        return false;
    }
};

// Runs the function at r.target with the registers of `r`, again for every X86Resume that this activation owns. Returns when the guest's function returned.
void x86_resume(X86Context& ctx, uint8_t* base, X86Resume r, const X86Activation& self);

// Before a direct call of a setjmp: longjmp will ask to go on at `return_address` with esp as it is after the call returned.
void x86_note_setjmp(X86Context& ctx, uint32_t return_address, uint32_t esp_after, const X86Activation& self);
void x86_forget_setjmps(X86Context& ctx);       // when a guest thread ends
void x86_forget_setjmps(X86Context& ctx, const X86Activation& self);

// In a function that calls setjmp: what it noted ends with it. A longjmp to an activation that is over stops the guest with both addresses.
struct X86SetjmpScope {
    X86Context& ctx;
    const X86Activation& self;
    ~X86SetjmpScope() { if (ctx.setjmps) x86_forget_setjmps(ctx, self); }
};

// In the function of a place whose code calls setjmp: the activation that x86_resume runs it for. Null when it was not x86_resume that called it, because another
// function runs into this code; then x86_enter_place gives it an activation of its own and calls it again.
const X86Activation* x86_resumed(X86Context& ctx, uint32_t place);
void x86_enter_place(X86Context& ctx, uint8_t* base, uint32_t place);

}  // namespace nue::legacy::x86
