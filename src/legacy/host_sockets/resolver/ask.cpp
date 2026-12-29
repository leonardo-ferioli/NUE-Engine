// The system's resolver, with its errors.
#include "resolver/ask.hpp"
#include "system/platform.hpp"

#include <algorithm>

namespace nue::legacy::host_sockets {
namespace {
Error from_resolver(int e) {
    if (e == 0) return Error::None;
    if (e == EAI_AGAIN) return Error::NameTryAgain;
    if (e == EAI_MEMORY) return Error::NoBuffers;
#if defined(EAI_SYSTEM)
    if (e == EAI_SYSTEM) return host::last_error();
#endif
    if (e == EAI_FAIL) return Error::Unknown;               // "it will never work": what a console calls NO_RECOVERY
    return Error::NameNotFound;                             // no such name, or none with an address
}
}  // namespace

namespace host {
Resolved ask_system(const std::string& name) {
    Resolved r;
    if (r.error = start(); r.error != Error::None) return r;
    addrinfo hints{}, *list = nullptr;
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;                        // else every address comes once for each kind of socket
    hints.ai_flags = AI_CANONNAME;
    if (r.error = from_resolver(::getaddrinfo(name.c_str(), nullptr, &hints, &list)); r.error != Error::None) return r;
    for (const addrinfo* i = list; i; i = i->ai_next) {
        if (i->ai_canonname && r.canonical.empty()) r.canonical = i->ai_canonname;
        if (i->ai_family != AF_INET && i->ai_family != AF_INET6) continue;
        Address a = from_native(i->ai_addr);
        a.port = 0;
        if (std::find(r.addresses.begin(), r.addresses.end(), a) == r.addresses.end()) r.addresses.push_back(a);
    }
    ::freeaddrinfo(list);
    if (r.canonical.empty()) r.canonical = name;
    if (r.addresses.empty()) r.error = Error::NameNotFound;
    return r;
}
}  // namespace host

Resolved look_up_address(const Address& address, Reach reach) {
    Resolved r;
    Address a = address.unmapped();
    a.port = 0;
    r.addresses.push_back(a);
    if (a.is_loopback()) { r.canonical = "localhost"; return r; }
    r.error = reach == Reach::Internet ? host::start() : Error::NameNotFound;
    if (r.error != Error::None) return r;
    auto n = host::to_native(a);
    char name[1025];                                        // NI_MAXHOST
    r.error = from_resolver(::getnameinfo(n.get(), n.size, name, sizeof name, nullptr, 0, NI_NAMEREQD));
    if (r.error == Error::None) r.canonical = name;
    return r;
}

}  // namespace nue::legacy::host_sockets
