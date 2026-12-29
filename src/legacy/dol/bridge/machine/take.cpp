// How an exception is served: a call of the program's handler, on the running stack, from a place where recompiled code can be interrupted.
#include "guest_impl.hpp"
#include "machine/numbers.hpp"

namespace nue::legacy::dol::bridge {

// The vectors store the interrupted registers in the current context. So a handler that turns EE on itself is interrupted only after it has put another context in place;
// before that the console would write over the registers of the thread.
bool GuestImpl::may_take() const { return (ctx_.msr & kEe) && (!frame_ || frame_->context != word(kCurrentContext)); }

bool GuestImpl::deliver() {
    constexpr int kMostAtOnce = 64;                             // a handler that acknowledges nothing would hold the interrupted code for ever; here it creeps on
    Exception next;
    int n = 0;
    while (n < kMostAtOnce && (lines_.pending() || decrementer_passed_) && may_take() && choose(next)) {
        if (!next.interrupt) decrementer_passed_ = false;
        take(next);
        ++n;
    }
    return n != 0;
}

// Returns when the interrupted code goes on: when the handler has returned, or when somebody has loaded the context again (ppc_resume), which may be many threads later.
// The function has a setjmp in it: what it reads after the second return is not written after the first.
__attribute__((noinline)) void GuestImpl::take(const Exception& next) {
    const Exception exception = next;
    const ppc::PPCContext750 before = ctx_;
    const uint32_t context = word(kCurrentContext);
    Frame frame{frame_, context};
    if (context) {
        write_context(context);
        ctx_.r3.u64 = context;                                  // the name of the save
        if (PPC_SETJMP(ppc::ppc_save(ctx_, __builtin_frame_address(0))) == 0) {
            frame_ = &frame;
            serve(exception, context);
        } else {
            ppc::ppc_resumed(ctx_);
        }
        close_context(context);
    } else {
        frame_ = &frame;
        serve(exception, context);
    }
    frame_ = frame.below;
    put_back(before);
    if (context) ppc::ppc_leave(ctx_, __builtin_frame_address(0));
}

void GuestImpl::serve(const Exception& next, uint32_t context) {
    ctx_.msr = (ctx_.msr & ~kClearedByException) | kTranslation;
    if (next.interrupt && threads_) threads_->lock(true);
    ppc::call750<void>(ctx_, base_, next.handler, next.number, context);
    if (!next.interrupt || !threads_) return;                   // the SDK's handler of the decrementer does the rest itself
    ctx_.msr &= ~kEe;
    threads_->lock(false);
    threads_->reschedule();
}

}  // namespace nue::legacy::dol::bridge
