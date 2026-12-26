// WSAEventSelect: what happened to a socket, kept in it and told through an event.
#include "socket/socket.hpp"

#include <bit>

namespace nue::legacy::xone::net {

void Socket::tell(uint32_t event, int32_t error) {
    if (!(selection_.armed & event)) return;
    selection_.armed &= ~event;
    selection_.recorded |= event;
    selection_.errors[std::countr_zero(event)] = error;
    kernel::set_event(*selection_.event);
}
void Socket::allow(uint32_t event) {                        // the program made the call that asks for the next one
    selection_.armed |= selection_.selected & event;
    if (event == kEventRead) selection_.armed |= selection_.selected & kEventUrgent;
}

uint32_t Socket::wanted_events() const {
    const uint32_t armed = selection_.armed;
    if (!armed) return 0;
    if (listening_) return armed & kEventAccept ? uint32_t(host::kRead) : 0;
    if (type == kStream && !connected_) return 0;
    if (type == kDatagram && !bound_) return armed & kEventWrite ? uint32_t(host::kWrite) : 0;
    uint32_t w = armed & kEventWrite ? uint32_t(host::kWrite) : 0;
    // While data that was told waits to be read there is nothing to watch: the end of the connection comes after it.
    const bool unread = selection_.selected & kEventRead && !(armed & kEventRead);
    if (!unread && armed & (kEventRead | kEventClose)) w |= host::kRead;
    if (armed & kEventUrgent) w |= host::kUrgent;
    return w;
}
void Socket::look_for_events(uint32_t what) {
    if (!selection_.armed) return;
    if (what & host::kWrite) tell(kEventWrite, 0);
    if (what & host::kUrgent) tell(kEventUrgent, 0);
    if (!(what & (host::kRead | host::kFailed))) return;
    if (listening_) { tell(kEventAccept, 0); return; }
    char byte;
    const host::Buffer one{1, &byte};
    uint32_t flags = kPeek, n = 0;
    const int32_t e = host::receive(fd_, &one, 1, flags, nullptr, n);       // is it data, the end or an error?
    if (e == kWouldBlock) return;
    if (type == kDatagram || e == kMessageSize || (!e && n)) { tell(kEventRead, e == kMessageSize ? 0 : e); if (!(selection_.selected & kEventRead)) selection_.armed &= ~kEventClose; }
    else tell(kEventClose, e);
}

int32_t Socket::select_events(Ref<kernel::Event> event, uint32_t which) {
    std::lock_guard lock(mutex_);
    if (fd_ == host::kNone) return kNotSocket;
    selection_ = {};
    if (which) {
        selection_.event = std::move(event);
        selection_.selected = selection_.armed = which;
        nonblocking_ = true;
    }
    refresh();
    return kOk;
}
int32_t Socket::take_events(kernel::Event* reset, NetworkEvents& out) {
    std::lock_guard lock(mutex_);
    if (fd_ == host::kNone) return kNotSocket;
    if (reset) kernel::reset_event(*reset);
    out.happened = int32_t(std::exchange(selection_.recorded, 0));
    for (int i = 0; i < 10; ++i) if (out.happened >> i & 1) out.errors[i] = std::exchange(selection_.errors[i], 0);
    return kOk;
}

}  // namespace nue::legacy::xone::net
