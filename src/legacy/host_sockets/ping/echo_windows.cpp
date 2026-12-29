// The echo of Windows: a call of its own, that any program may use.
#include "system/platform.hpp"

#if defined(_WIN32)
#include "ping/echo.hpp"

#include <algorithm>
#include <cstring>
// in this order
#include <iphlpapi.h>
#include <icmpapi.h>

namespace nue::legacy::host_sockets::host {
namespace {
Error from_status(DWORD status) {
    switch (status) {
    case IP_SUCCESS: return Error::None;
    case IP_REQ_TIMED_OUT: return Error::TimedOut;
    case IP_DEST_NET_UNREACHABLE: case ERROR_NETWORK_UNREACHABLE: return Error::NetworkUnreachable;
    case IP_DEST_HOST_UNREACHABLE: case IP_DEST_PROT_UNREACHABLE: case IP_DEST_PORT_UNREACHABLE: case IP_TTL_EXPIRED_TRANSIT: case ERROR_HOST_UNREACHABLE: return Error::HostUnreachable;
    case IP_PACKET_TOO_BIG: return Error::MessageSize;
    case IP_NO_RESOURCES: return Error::NoBuffers;
    case ERROR_ACCESS_DENIED: return Error::Access;
    default: return error_from(int(status));
    }
}
}  // namespace

Echo echo(const Address& to, const std::vector<uint8_t>& data, uint32_t milliseconds, uint8_t hops) {
    Echo r;
    r.from = to;
    const HANDLE icmp = ::IcmpCreateFile();
    if (icmp == INVALID_HANDLE_VALUE) { r.error = from_status(::GetLastError()); return r; }
    IP_OPTION_INFORMATION options{};
    options.Ttl = hops;
    IPAddr address;
    std::memcpy(&address, to.bytes.data(), 4);
    std::vector<uint64_t> room((sizeof(ICMP_ECHO_REPLY) + data.size() + 64) / sizeof(uint64_t) + 1);        // the answer, its data, and what the call needs for itself
    const DWORD answers = ::IcmpSendEcho(icmp, address, const_cast<uint8_t*>(data.data()), WORD(data.size()), &options, room.data(), DWORD(room.size() * sizeof(uint64_t)), std::max(milliseconds, 1u));
    if (!answers) {
        r.error = from_status(::GetLastError());
    } else {
        const auto& reply = *reinterpret_cast<const ICMP_ECHO_REPLY*>(room.data());
        r.error = from_status(reply.Status);
        if (r.error == Error::None) {
            r.milliseconds = reply.RoundTripTime;
            const auto* bytes = static_cast<const uint8_t*>(reply.Data);
            r.data.assign(bytes, bytes + reply.DataSize);
        }
    }
    ::IcmpCloseHandle(icmp);
    return r;
}

}  // namespace nue::legacy::host_sockets::host
#endif
