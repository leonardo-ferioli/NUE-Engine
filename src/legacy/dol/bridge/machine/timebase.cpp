// The decrementer: a counter of 32 bits that goes down with every tick of the time base. When it passes zero, that is when its highest bit turns from 0 to 1, exception 8
// waits until EE allows it; a new value does not call it back.
#include "guest_impl.hpp"

namespace nue::legacy::dol::bridge {

void GuestImpl::set_decrementer(uint32_t value) {
    const uint32_t before = decrementer();
    clock_->cancel(decrementer_event_);
    decrementer_end_ = clock_->now() + value;
    await_decrementer();
    if (!(before >> 31) && value >> 31) {                       // the program can turn that bit itself
        decrementer_passed_ = true;
        look_soon();
    }
}

void GuestImpl::await_decrementer() {
    decrementer_event_ = clock_->at(decrementer_end_ + 1, [this] {
        decrementer_passed_ = true;
        look_soon();
        decrementer_end_ += uint64_t(1) << 32;                  // it goes on from FFFFFFFF
        await_decrementer();
    });
}

}  // namespace nue::legacy::dol::bridge
