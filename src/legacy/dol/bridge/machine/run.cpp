// The life of a program: the start, the looks around at its loops, the waits, the end.
#include "guest_impl.hpp"
#include "nue_legacy/ppc/guest.hpp"

#include <algorithm>

namespace nue::legacy::dol::bridge {

void GuestImpl::start(uint32_t entry) {
    if (running_) ppc::fatal("dol_bridge: start(%08x) while the program runs", entry);
    thread_ = std::this_thread::get_id();
    running_ = true;
    ctx_.lr = 0;
    refill();
    if (PPC_SETJMP(leave_) == 0) ppc::ppc_call(ctx_, base_, entry);
    running_ = false;
    stop_.store(false, std::memory_order_release);
}

void GuestImpl::stop() {
    stop_.store(true, std::memory_order_release);
    look_soon();
}

void GuestImpl::leave() {
    for (; frame_; frame_ = frame_->below) if (frame_->context) ppc::ppc_forget(frame_->context);      // handlers that will not come to their end
    if (threads_) threads_->leave();
    jump_out();
}

void GuestImpl::jump_out() {
    PPC_LONGJMP(leave_, 1);
}

// Another thread cannot write the counter: the guest comes by within one budget of branches, and a waiting one looks every few milliseconds.
void GuestImpl::look_soon() {
    if (std::this_thread::get_id() == thread_.load(std::memory_order_relaxed)) ctx_.downcount = std::min(ctx_.downcount, 1);
}
void GuestImpl::refill() { ctx_.downcount = int32_t(desc_.loop_budget); }

void GuestImpl::poll() {
    clock_->loop_edge();
    clock_->run_due();
    refill();
    if (leaving()) leave();
    const bool took = deliver();
    if (threads_) threads_->polled(took);
}

void GuestImpl::msr_changed() {
    if (lines_.pending() || decrementer_passed_) deliver();
}

void GuestImpl::wait() {
    if (leaving()) leave();
    Exception next;
    const auto wanted = [&] { return clock_->due() || leaving() || ((lines_.pending() || decrementer_passed_) && may_take() && choose(next)); };
    while (!wanted() && clock_->idle()) {}
    clock_->run_due();
    refill();
    if (leaving()) leave();
    deliver();
}

}  // namespace nue::legacy::dol::bridge
