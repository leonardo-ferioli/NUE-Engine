// The host's headers, and in few functions what differs between the systems. Only the .cpp files of this module include it.
#pragma once
#include "nue_legacy/host_sockets/socket.hpp"

#if defined(_WIN32)
#if !defined(WIN32_LEAN_AND_MEAN)
#define WIN32_LEAN_AND_MEAN
#endif
#if !defined(NOMINMAX)
#define NOMINMAX
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <arpa/inet.h>
#include <cerrno>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <unistd.h>
#endif

namespace nue::legacy::host_sockets {

struct Inside {                                             // what poll() has to know of a socket
    static bool idle(const Socket& s) { return s.type_ == Type::Stream && s.phase_ == Socket::Phase::Fresh; }
    static bool connecting(const Socket& s) { return s.phase_ == Socket::Phase::Connecting; }
    static bool failed(const Socket& s) { return s.phase_ == Socket::Phase::Failed; }
};

namespace host {

#if defined(_WIN32)
using Fd = SOCKET;
#else
using Fd = int;
#endif

Error start();                                              // before anything else: Windows wants to be asked once
Error error_from(int host_error);                           // errno, or a WSA number
Error last_error();                                         // of the call that just failed

struct NativeAddress {
    sockaddr_storage storage{};
    socklen_t size = sizeof(sockaddr_storage);
    sockaddr* get() { return reinterpret_cast<sockaddr*>(&storage); }
};
NativeAddress to_native(const Address& address);
Address from_native(const sockaddr* address);               // of another family than the two: "any"

// The same address for a socket of either family: 1.2.3.4 and ::ffff:1.2.3.4. false: an IPv6 address for an IPv4 socket.
bool fit(const Address& address, bool v6, Address& out);
Address this_machine(const Address& like);                  // the loopback address of the family (and with the port) of another one

Error open(Type type, bool v6, Fd& out);                    // non-blocking, closed on exec, without signals
Error accept(Fd listener, Fd& out, NativeAddress& from);
void close(Fd fd);

// MessageSize: a datagram was cut, `received` has what fits.
Error receive(Fd fd, std::span<uint8_t> data, uint32_t flags, size_t& received, NativeAddress& from);
Error send(Fd fd, std::span<const uint8_t> data, uint32_t flags, size_t& sent, NativeAddress* to);
int pending_error(Fd fd);                                   // SO_ERROR, which it clears

// Windows only, elsewhere nothing: report_refusals(false) keeps "nobody is there" answers to datagrams from ending the next receive, refuse_at_once makes a connection
// to a closed port of this machine fail like elsewhere and not after two seconds, connect_failed asks select(), because WSAPoll of older versions does not say it.
void report_refusals(Fd fd, bool yes);
void refuse_at_once(Fd fd);
bool connect_failed(Fd fd);

}  // namespace host
}  // namespace nue::legacy::host_sockets
