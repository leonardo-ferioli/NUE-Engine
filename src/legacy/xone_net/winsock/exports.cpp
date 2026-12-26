// ws2_32.dll: the numbers are those of Windows Sockets 2, which programs import instead of the names.
#include "winsock/api.hpp"
#include "nue_legacy/xone/library.hpp"

namespace nue::legacy::xone::net {

static NetworkConfig& config() { static auto* c = new NetworkConfig; return *c; }
const NetworkConfig& network() { return config(); }

#define ORDINAL(number, function) NUE_XONE_ORDINAL("ws2_32.dll", number, function)
#define NAMED(function) NUE_XONE_EXPORT("ws2_32.dll", function)
#define NOTED(function, note) NUE_XONE_EXPORT_AS("ws2_32.dll", #function, function, Done, note)
static const Export kExports[] = {
    ORDINAL(1, accept), ORDINAL(2, bind), ORDINAL(3, closesocket), ORDINAL(4, connect), ORDINAL(5, getpeername), ORDINAL(6, getsockname), ORDINAL(7, getsockopt), ORDINAL(8, htonl),
    ORDINAL(9, htons), ORDINAL(10, ioctlsocket), ORDINAL(11, inet_addr), ORDINAL(12, inet_ntoa), ORDINAL(13, listen), ORDINAL(14, ntohl), ORDINAL(15, ntohs), ORDINAL(16, recv),
    ORDINAL(17, recvfrom), ORDINAL(18, select), ORDINAL(19, send), ORDINAL(20, sendto), ORDINAL(21, setsockopt), ORDINAL(22, shutdown), ORDINAL(23, socket), ORDINAL(51, gethostbyaddr),
    ORDINAL(52, gethostbyname), ORDINAL(57, gethostname), ORDINAL(111, WSAGetLastError), ORDINAL(112, WSASetLastError), ORDINAL(115, WSAStartup), ORDINAL(116, WSACleanup),
    Export{"__WSAFDIsSet", 151, [] { return ::nue::legacy::xone::host<&WSAFDIsSet>("ws2_32.dll!__WSAFDIsSet"); }, Status::Done, ""},
    NAMED(WSASocketW), NOTED(WSASend, "without completion routines"), NOTED(WSASendTo, "without completion routines"), NOTED(WSARecv, "without completion routines"),
    NOTED(WSARecvFrom, "without completion routines"), NAMED(WSAGetOverlappedResult), NAMED(WSACreateEvent), NAMED(WSACloseEvent), NAMED(WSASetEvent), NAMED(WSAResetEvent),
    NAMED(WSAWaitForMultipleEvents), NAMED(WSAEventSelect), NAMED(WSAEnumNetworkEvents), NAMED(WSAPoll), NAMED(getaddrinfo), NAMED(freeaddrinfo), NAMED(getnameinfo), NAMED(GetAddrInfoW),
    NAMED(FreeAddrInfoW), NAMED(inet_pton), NAMED(inet_ntop),
};

void add_network(const NetworkConfig& value) {
    config() = value;
    add_library("ws2_32.dll", kExports, std::size(kExports));
}

}  // namespace nue::legacy::xone::net
