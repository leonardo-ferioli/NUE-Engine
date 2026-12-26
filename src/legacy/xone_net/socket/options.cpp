// Options that belong to the guest's socket rather than to the host's; the rest go to the host.
#include "socket/socket.hpp"

#include <algorithm>

namespace nue::legacy::xone::net {
namespace {
constexpr int32_t kSocketLevel = 0xFFFF;
int32_t number(const void* value, int32_t size) { int32_t v = 0; std::memcpy(&v, value, size_t(std::clamp(size, 0, 4))); return v; }
}  // namespace

int32_t Socket::set_option(int32_t level, int32_t name, const void* value, int32_t size) {
    std::lock_guard lock(mutex_);
    if (fd_ == host::kNone) return kNotSocket;
    if (!value || size < 1) return kFault;
    const int32_t v = number(value, size);
    if (level == kSocketLevel) switch (name) {
        case 0x1005: if (size < 4) return kFault; send_timeout_ = v; return kOk;
        case 0x1006: if (size < 4) return kFault; receive_timeout_ = v; return kOk;
        case 0x1001: if (size < 4) return kFault; send_buffer_ = v; host::set_option(fd_, level, name, value, size); return kOk;       // the host may give less or more
        case 0x1002: if (size < 4) return kFault; receive_buffer_ = v; host::set_option(fd_, level, name, value, size); return kOk;
        case 0x20: if (type != kDatagram) return kNoOption; break;
        case 2: case 0x1007: case 0x1008: return kNoOption;                 // SO_ACCEPTCONN, SO_ERROR, SO_TYPE: only to read
        case 0x700B: case 0x7010: return kOk;                               // SO_UPDATE_ACCEPT_CONTEXT, SO_UPDATE_CONNECT_CONTEXT
        default: break;
    }
    if ((level == 0 || level == 41) && (name == 12 || name == 13) && network().reach == Reach::Machine) return kOk;         // a group that nobody else can be in
    const int32_t e = host::set_option(fd_, level, name, value, size);
    if (!e && level == 41 && name == 27) only_v6_ = v != 0;
    return e;
}

int32_t Socket::get_option(int32_t level, int32_t name, void* value, int32_t& size) {
    std::lock_guard lock(mutex_);
    if (fd_ == host::kNone) return kNotSocket;
    const auto give = [&](int32_t v) -> int32_t { if (!value || size < 4) return kFault; std::memcpy(value, &v, 4); size = 4; return kOk; };
    if (level == kSocketLevel) switch (name) {
        case 0x1005: return give(send_timeout_);
        case 0x1006: return give(receive_timeout_);
        case 0x1001: return give(send_buffer_);
        case 0x1002: return give(receive_buffer_);
        case 0x1008: return give(type);
        case 0x1007: { const int32_t e = std::exchange(error_, 0); return give(e ? e : host::take_error(fd_)); }
        case 0x2003: return give(type == kDatagram ? 65507 : -1);      // SO_MAX_MSG_SIZE
        case 2: return give(listening_);
        case 0x20: if (type != kDatagram) return kNoOption; break;
        default: break;
    }
    return host::get_option(fd_, level, name, value, size);
}

}  // namespace nue::legacy::xone::net
