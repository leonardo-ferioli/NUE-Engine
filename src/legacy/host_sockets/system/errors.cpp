// The names of the errors, and what each system calls them. README.md has the same table to read.
#include "system/platform.hpp"

#include "nue/core.h"

#include <atomic>
#include <iterator>

namespace nue::legacy::host_sockets {

const char* name(Error error) {
    static constexpr const char* kNames[] = {
        "None", "WouldBlock", "InProgress", "Already", "Interrupted", "Invalid", "NotSocket", "AddressRequired", "AddressInUse", "AddressNotAvailable", "Access", "MessageSize", "Protocol",
        "OptionNotSupported", "NotSupported", "FamilyNotSupported", "NetworkDown", "NetworkUnreachable", "HostUnreachable", "ConnectionReset", "ConnectionAborted", "ConnectionRefused",
        "NotConnected", "IsConnected", "ShutDown", "TimedOut", "NoBuffers", "TooManyFiles", "NameNotFound", "NameTryAgain", "TlsFailed", "Unknown"};
    static_assert(std::size(kNames) == size_t(Error::Unknown) + 1);
    return size_t(error) < std::size(kNames) ? kNames[size_t(error)] : "?";
}

namespace host {
namespace {
struct Entry { int host; Error error; };
#if defined(_WIN32)
constexpr Entry kErrors[] = {
    {WSAEWOULDBLOCK, Error::WouldBlock}, {WSAEINPROGRESS, Error::InProgress}, {WSAEALREADY, Error::Already}, {WSAEINTR, Error::Interrupted},
    {WSAEINVAL, Error::Invalid}, {WSAEFAULT, Error::Invalid}, {WSA_INVALID_PARAMETER, Error::Invalid}, {WSAENOTSOCK, Error::NotSocket}, {WSAEBADF, Error::NotSocket},
    {WSAEDESTADDRREQ, Error::AddressRequired}, {WSAEADDRINUSE, Error::AddressInUse}, {WSAEADDRNOTAVAIL, Error::AddressNotAvailable}, {WSAEACCES, Error::Access},
    {WSAEMSGSIZE, Error::MessageSize}, {WSAEPROTOTYPE, Error::Protocol}, {WSAEPROTONOSUPPORT, Error::Protocol}, {WSAENOPROTOOPT, Error::OptionNotSupported},
    {WSAEOPNOTSUPP, Error::NotSupported}, {WSAESOCKTNOSUPPORT, Error::NotSupported}, {WSAEAFNOSUPPORT, Error::FamilyNotSupported}, {WSAEPFNOSUPPORT, Error::FamilyNotSupported},
    {WSAENETDOWN, Error::NetworkDown}, {WSASYSNOTREADY, Error::NetworkDown}, {WSANOTINITIALISED, Error::NetworkDown}, {WSAENETUNREACH, Error::NetworkUnreachable},
    {WSAEHOSTUNREACH, Error::HostUnreachable}, {WSAEHOSTDOWN, Error::HostUnreachable}, {WSAECONNRESET, Error::ConnectionReset}, {WSAENETRESET, Error::ConnectionReset},
    {WSAECONNABORTED, Error::ConnectionAborted}, {WSAECONNREFUSED, Error::ConnectionRefused}, {WSAENOTCONN, Error::NotConnected}, {WSAEISCONN, Error::IsConnected},
    {WSAESHUTDOWN, Error::ShutDown}, {WSAETIMEDOUT, Error::TimedOut}, {WSAENOBUFS, Error::NoBuffers}, {WSA_NOT_ENOUGH_MEMORY, Error::NoBuffers},
    {WSAEMFILE, Error::TooManyFiles}, {WSAEPROCLIM, Error::TooManyFiles}};
#else
constexpr Entry kErrors[] = {
    {EAGAIN, Error::WouldBlock}, {EWOULDBLOCK, Error::WouldBlock}, {EINPROGRESS, Error::InProgress}, {EALREADY, Error::Already}, {EINTR, Error::Interrupted},
    {EINVAL, Error::Invalid}, {EFAULT, Error::Invalid}, {ENOTSOCK, Error::NotSocket}, {EBADF, Error::NotSocket},
    {EDESTADDRREQ, Error::AddressRequired}, {EADDRINUSE, Error::AddressInUse}, {EADDRNOTAVAIL, Error::AddressNotAvailable}, {ENODEV, Error::AddressNotAvailable},
    {EACCES, Error::Access}, {EPERM, Error::Access},
    {EMSGSIZE, Error::MessageSize}, {EPROTO, Error::Protocol}, {EPROTOTYPE, Error::Protocol}, {EPROTONOSUPPORT, Error::Protocol}, {ENOPROTOOPT, Error::OptionNotSupported},
    {EOPNOTSUPP, Error::NotSupported}, {ENOTSUP, Error::NotSupported}, {ESOCKTNOSUPPORT, Error::NotSupported}, {EAFNOSUPPORT, Error::FamilyNotSupported}, {EPFNOSUPPORT, Error::FamilyNotSupported},
    {ENETDOWN, Error::NetworkDown}, {ENETUNREACH, Error::NetworkUnreachable},
    {EHOSTUNREACH, Error::HostUnreachable}, {EHOSTDOWN, Error::HostUnreachable}, {ECONNRESET, Error::ConnectionReset}, {ENETRESET, Error::ConnectionReset},
    {ECONNABORTED, Error::ConnectionAborted}, {ECONNREFUSED, Error::ConnectionRefused}, {ENOTCONN, Error::NotConnected}, {EISCONN, Error::IsConnected},
    {EPIPE, Error::ShutDown}, {ESHUTDOWN, Error::ShutDown}, {ETIMEDOUT, Error::TimedOut}, {ENOBUFS, Error::NoBuffers}, {ENOMEM, Error::NoBuffers},
    {EMFILE, Error::TooManyFiles}, {ENFILE, Error::TooManyFiles}};
#endif
}  // namespace

Error error_from(int e) {
    if (e == 0) return Error::None;
    for (const Entry& entry : kErrors) if (entry.host == e) return entry.error;
    static std::atomic<int> told{0};
    if (told.exchange(e) != e) nue_log_write(NUE_LOG_WARN, "host_sockets", nullptr, 0, "the system answered with error %d, which has no name here", e);
    return Error::Unknown;
}
Error last_error() {
#if defined(_WIN32)
    return error_from(::WSAGetLastError());
#else
    return error_from(errno);
#endif
}

}  // namespace host
}  // namespace nue::legacy::host_sockets
