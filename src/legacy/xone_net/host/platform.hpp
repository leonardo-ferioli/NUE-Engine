// The host's headers and what differs between them.
#pragma once
#include "host/host_socket.hpp"

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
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
#include <sys/uio.h>
#include <unistd.h>
#endif

namespace nue::legacy::xone::net::host {
#if defined(_WIN32)
using Native = SOCKET;
#else
using Native = int;
#endif
int32_t last_error();                                       // of the call that just failed, as an Error
int32_t error_from(int host_error);

struct NativeAddress { sockaddr_storage storage{}; socklen_t size = 0; sockaddr* get() { return reinterpret_cast<sockaddr*>(&storage); } };
NativeAddress to_native(const Address& a);
Address from_native(const sockaddr* a);
}  // namespace nue::legacy::xone::net::host
