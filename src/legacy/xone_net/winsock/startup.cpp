#include "winsock/api.hpp"

#include "nue/core.h"

#include <cstdio>

namespace nue::legacy::xone::net {

static std::atomic<int32_t> g_started{0};

int32_t WSAStartup(uint16_t version, WsaData* data) {
    if (!data) return kFault;
    const uint8_t major = uint8_t(version), minor = uint8_t(version >> 8);
    static const int32_t host = host::start();
    if (host) return host;
    *data = {};
    data->high_version = 0x0202;
    data->version = !major || major > 2 || (major == 2 && minor > 2) ? uint16_t(0x0202) : major == 1 && minor > 1 ? uint16_t(0x0101) : version;
    std::snprintf(data->description, sizeof data->description, "WinSock 2.0");
    std::snprintf(data->status, sizeof data->status, "Running");
    if (major == 1) { data->max_sockets = 32767; data->max_datagram = 65467; }
    if (!major) return kVersionNotSupported;
    g_started.fetch_add(1);
    return kOk;
}
int32_t WSACleanup() {
    int32_t n = g_started.load();
    while (n > 0) if (g_started.compare_exchange_weak(n, n - 1)) return 0;
    return result(kNotInitialised);
}
int32_t WSAGetLastError() { return int32_t(kernel::last_error()); }
void WSASetLastError(int32_t error) { kernel::set_last_error(uint32_t(error)); }

bool ready() {
    if (g_started.load(std::memory_order_acquire) > 0) return true;
    kernel::set_last_error(kNotInitialised);
    return false;
}
Ref<Socket> socket_of(uint64_t handle) {
    if (!ready()) return {};
    Ref<kernel::Object> o = kernel::find_object(handle);
    if (!o || o->kind != kernel::Kind::Socket) { kernel::set_last_error(kNotSocket); return {}; }
    return Ref<Socket>(static_cast<Socket*>(o.get()));
}
uint64_t open_handle_for(Ref<Socket> s) {
    const uint64_t h = kernel::open_handle(std::move(s));
    if (h) return h;
    kernel::set_last_error(kTooMany);
    return ~0ull;
}

}  // namespace nue::legacy::xone::net
