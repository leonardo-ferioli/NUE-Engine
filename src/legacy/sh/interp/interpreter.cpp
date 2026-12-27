#include "nue_legacy/sh/interp/interpreter.hpp"

namespace nue::legacy::sh::interp {

// Not written yet.
void Interpreter::step(Context& ctx, uint8_t* base) const {
    (void)base;
    (void)profile_;
    (void)access_;
    fatal("sh: the interpreter is not written yet (at %08X)", ctx.pc);
}
void Interpreter::run(Context& ctx, uint8_t* base, uint32_t until, bool (*leave)(void*, uint32_t), void* user) const {
    while (ctx.pc != until && ctx.pc != kParked && !(leave && leave(user, ctx.pc))) step(ctx, base);
}

}  // namespace nue::legacy::sh::interp
