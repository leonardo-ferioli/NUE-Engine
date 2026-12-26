// Operations that end later: in an OVERLAPPED, an event or a completion port.
#include "socket/socket.hpp"

#include <algorithm>

namespace nue::legacy::xone::net {

// Completion ports speak of Windows' errors, not of the sockets'.
static constexpr struct { int32_t socket; uint32_t windows; } kErrors[] = {
    {kMessageSize, 234 /* ERROR_MORE_DATA */}, {kConnectionReset, 64 /* ERROR_NETNAME_DELETED */}, {kConnectionAborted, 1236 /* ERROR_CONNECTION_ABORTED */}, {kTimedOut, 121 /* ERROR_SEM_TIMEOUT */},
    {kRefused, 1225 /* ERROR_CONNECTION_REFUSED */}, {kNetworkUnreachable, 1231 /* ERROR_NETWORK_UNREACHABLE */}, {kHostUnreachable, 1232 /* ERROR_HOST_UNREACHABLE */}};
uint32_t windows_error(const Socket& s, int32_t error) {
    if (error == kConnectionReset && s.type == kDatagram) return 1234;      // ERROR_PORT_UNREACHABLE
    for (const auto& e : kErrors) if (e.socket == error) return e.windows;
    return uint32_t(error);
}
int32_t socket_error(const Socket&, uint32_t error) {
    if (error == 1234) return kConnectionReset;
    for (const auto& e : kErrors) if (e.windows == error) return e.socket;
    return int32_t(error);
}

int32_t Socket::attempt_send(Operation& op) {
    uint64_t all = 0;
    for (const auto& b : op.buffers) all += b.size;
    for (;;) {
        std::vector<host::Buffer> rest;
        uint32_t skip = op.done, n = 0;
        for (const auto& b : op.buffers) { if (skip >= b.size && b.size) { skip -= b.size; continue; } rest.push_back({b.size - skip, b.data + skip}); skip = 0; }
        if (const int32_t e = send_now(rest.data(), uint32_t(rest.size()), op.flags, op.addressed ? &op.to : nullptr, n)) return e;
        op.done += n;
        if (type != kStream || op.done >= all) return kOk;
    }
}
int32_t Socket::attempt_receive(Operation& op) {
    Address from;
    uint32_t flags = op.flags, n = 0;
    const int32_t e = receive_now(op.buffers.data(), uint32_t(op.buffers.size()), flags, op.from ? &from : nullptr, n);
    if (e == kWouldBlock) return e;
    op.done = n;
    op.flags = flags;
    if (op.from && (!e || e == kMessageSize)) write_address(from, op.from, op.from_size);
    return e;
}
void Socket::finish(Operation& op, int32_t error) {
    op.overlapped->offset = op.flags;                       // WSAGetOverlappedResult gives them back
    kernel::end_io(*this, *op.overlapped, windows_error(*this, error), op.done);
}

int32_t Socket::send_later(std::unique_ptr<Operation> op, uint32_t& sent) {
    std::lock_guard lock(mutex_);
    if (fd_ == host::kNone) return kNotSocket;
    if (const int32_t refused = may_send(op->addressed ? &op->to : nullptr)) return refused;
    kernel::begin_io(*this, *op->overlapped);
    if (sends_.empty()) {
        const int32_t e = attempt_send(*op);
        if (e != kWouldBlock) { sent = op->done; if (!e) finish(*op, 0); return e; }
    }
    sends_.push_back(std::move(op));
    refresh();
    return kPending;
}
int32_t Socket::receive_later(std::unique_ptr<Operation> op, uint32_t& received) {
    std::lock_guard lock(mutex_);
    if (fd_ == host::kNone) return kNotSocket;
    if (const int32_t refused = may_receive()) return refused;
    kernel::begin_io(*this, *op->overlapped);
    if (receives_.empty()) {
        const int32_t e = attempt_receive(*op);
        if (e != kWouldBlock) { received = op->done; if (!e || e == kMessageSize) finish(*op, e); return e == kMessageSize ? int32_t(kPending) : e; }        // a datagram that was cut: told as the others
    }
    receives_.push_back(std::move(op));
    refresh();
    return kPending;
}
bool Socket::cancel(const Overlapped* one) {
    std::lock_guard lock(mutex_);
    bool any = false;
    for (auto* queue : {&receives_, &sends_})
        for (size_t i = 0; i < queue->size(); ) {
            if (one && (*queue)[i]->overlapped != one) { ++i; continue; }
            const auto op = std::move((*queue)[i]);
            queue->erase(queue->begin() + ptrdiff_t(i));
            finish(*op, kAborted);
            any = true;
        }
    refresh();
    return any;
}

}  // namespace nue::legacy::xone::net
