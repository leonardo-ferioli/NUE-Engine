#include "winsock/api.hpp"

#include "nue/core.h"

namespace nue::legacy::xone::net {
namespace {

std::unique_ptr<Operation> operation(const Buffer* buffers, uint32_t count, uint32_t flags, Overlapped* o) {
    auto op = std::make_unique<Operation>();
    op->overlapped = o;
    op->buffers.assign(buffers, buffers + count);
    op->flags = flags;
    return op;
}
bool refuse_routine(uint64_t routine) {                     // the layer has no alertable waits to call it from
    if (!routine) return false;
    NUE_LOGW("xone", "WSASend or WSARecv with a completion routine: not supported, only events and completion ports");
    kernel::set_last_error(kNotSupported);
    return true;
}
int32_t send_any(uint64_t h, const Buffer* buffers, uint32_t count, uint32_t* sent, uint32_t flags, const Address* to, Overlapped* o, uint64_t routine) {
    const auto s = socket_of(h);
    if (!s || refuse_routine(routine)) return -1;
    if (!buffers || !count) return result(kInvalid);
    uint32_t n = 0;
    int32_t e;
    if (o) {
        auto op = operation(buffers, count, flags, o);
        if (to && s->type == kDatagram) { op->addressed = true; op->to = *to; }
        e = s->send_later(std::move(op), n);
    } else {
        if (!sent) return result(kFault);
        e = s->send(buffers, count, flags, to, n);
    }
    if (sent && (!e || !o)) *sent = n;
    return result(e);
}
int32_t receive_any(uint64_t h, const Buffer* buffers, uint32_t count, uint32_t* received, uint32_t* flags, void* from, int32_t* from_size, Overlapped* o, uint64_t routine) {
    const auto s = socket_of(h);
    if (!s || refuse_routine(routine)) return -1;
    if (!buffers || !count) return result(kInvalid);
    if (!flags) return result(kFault);
    uint32_t n = 0;
    int32_t e;
    if (o) {
        auto op = operation(buffers, count, *flags, o);
        op->from = from;
        op->from_size = from ? from_size : nullptr;
        e = s->receive_later(std::move(op), n);
        if (!e) *flags = 0;
    } else {
        if (!received) return result(kFault);
        Address a;
        e = s->receive(buffers, count, *flags, from ? &a : nullptr, n);
        if ((!e || e == kMessageSize) && from && from_size && a.family) write_address(a, from, from_size);
    }
    if (received && (!e || e == kMessageSize)) *received = n;
    return result(e);
}

}  // namespace

int32_t WSASend(uint64_t s, const Buffer* buffers, uint32_t count, uint32_t* sent, uint32_t flags, Overlapped* o, uint64_t routine) { return send_any(s, buffers, count, sent, flags, nullptr, o, routine); }
int32_t WSASendTo(uint64_t h, const Buffer* buffers, uint32_t count, uint32_t* sent, uint32_t flags, const void* to, int32_t to_size, Overlapped* o, uint64_t routine) {
    Address a;
    if (to) {
        const auto s = socket_of(h);
        if (!s) return -1;
        if (s->type == kDatagram) if (const int32_t e = read_address(to, to_size, s->family, a)) return result(e);
    }
    return send_any(h, buffers, count, sent, flags, to ? &a : nullptr, o, routine);
}
int32_t WSARecv(uint64_t s, const Buffer* buffers, uint32_t count, uint32_t* received, uint32_t* flags, Overlapped* o, uint64_t routine) { return receive_any(s, buffers, count, received, flags, nullptr, nullptr, o, routine); }
int32_t WSARecvFrom(uint64_t s, const Buffer* buffers, uint32_t count, uint32_t* received, uint32_t* flags, void* from, int32_t* from_size, Overlapped* o, uint64_t routine) {
    return receive_any(s, buffers, count, received, flags, from, from_size, o, routine);
}

Bool WSAGetOverlappedResult(uint64_t h, Overlapped* o, uint32_t* bytes, Bool wait, uint32_t* flags) {
    const auto s = socket_of(h);
    if (!s) return 0;
    if (!o || !bytes || !flags) { result(kFault); return 0; }
    auto& status = reinterpret_cast<std::atomic<uint64_t>&>(o->internal);
    if (status.load(std::memory_order_acquire) == kernel::kStatusPending) {
        if (!wait) { result(kIncomplete); return 0; }
        const Handle event = o->event & ~Handle(1);
        const Ref<kernel::Waitable> object = event ? kernel::find_waitable(event) : Ref<kernel::Waitable>(s.get());
        if (!object) return 0;
        kernel::Waitable* const one[] = {object.get()};
        kernel::wait(one, 1, false, kernel::kInfinite);
    }
    *bytes = uint32_t(o->internal_high);
    *flags = o->offset;
    const uint32_t e = kernel::error_of(status.load(std::memory_order_acquire));
    if (!e) return 1;
    result(socket_error(*s, e));
    return 0;
}

}  // namespace nue::legacy::xone::net
