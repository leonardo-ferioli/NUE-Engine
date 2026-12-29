// What only Windows does in another way.
#include "system/platform.hpp"

#if defined(_WIN32)
#include <mstcpip.h>
#endif

namespace nue::legacy::host_sockets::host {

#if defined(_WIN32)
#if !defined(SIO_UDP_CONNRESET)
#define SIO_UDP_CONNRESET _WSAIOW(IOC_VENDOR, 12)
#endif
#if !defined(SIO_UDP_NETRESET)
#define SIO_UDP_NETRESET _WSAIOW(IOC_VENDOR, 15)
#endif

void report_refusals(Fd fd, bool yes) {
    BOOL value = yes;
    DWORD bytes = 0;
    ::WSAIoctl(fd, SIO_UDP_CONNRESET, &value, sizeof value, nullptr, 0, &bytes, nullptr, nullptr);
    value = FALSE;
    ::WSAIoctl(fd, SIO_UDP_NETRESET, &value, sizeof value, nullptr, 0, &bytes, nullptr, nullptr);
}

void refuse_at_once(Fd fd) {                                // Windows 10 1709 and later; the others go on waiting
#if defined(SIO_TCP_INITIAL_RTO)
    TCP_INITIAL_RTO_PARAMETERS once{};
    once.Rtt = 254;                                         // milliseconds; between two sockets of one machine any time is long
    once.MaxSynRetransmissions = UCHAR(-2);                 // TCP_INITIAL_RTO_NO_SYN_RETRANSMISSIONS, which not every SDK names
    DWORD bytes = 0;
    ::WSAIoctl(fd, SIO_TCP_INITIAL_RTO, &once, sizeof once, nullptr, 0, &bytes, nullptr, nullptr);
#else
    static_cast<void>(fd);
#endif
}

bool connect_failed(Fd fd) {
    fd_set failed;
    failed.fd_count = 1;
    failed.fd_array[0] = fd;
    const timeval now{0, 0};
    return ::select(0, nullptr, nullptr, &failed, &now) > 0;
}
#else
void report_refusals(Fd, bool) {}
void refuse_at_once(Fd) {}
bool connect_failed(Fd) { return false; }
#endif

}  // namespace nue::legacy::host_sockets::host
