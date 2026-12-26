// Names of machines and services, from the system.
#include "host/platform.hpp"

namespace nue::legacy::xone::net::host {

static int32_t resolver_error(int e) {
#if defined(_WIN32)
    return e;
#else
    switch (e) {
    case 0: return kOk;
    case EAI_AGAIN: return kTryAgain;
    case EAI_FAIL: return kNoRecovery;
    case EAI_MEMORY: return kNotEnoughMemory;
    case EAI_FAMILY: return kNoFamily;
    default: return kHostNotFound;
    }
#endif
}

int32_t resolve(const char* name, int32_t family, std::vector<Address>& out, std::string& canonical) {
    addrinfo hints{}, *list = nullptr;
    hints.ai_family = family == kInet6 ? AF_INET6 : family == kInet ? AF_INET : AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;
    hints.ai_flags = AI_CANONNAME;
    if (const int e = ::getaddrinfo(name, nullptr, &hints, &list)) return resolver_error(e);
    for (const addrinfo* a = list; a; a = a->ai_next) {
        if (a->ai_canonname && canonical.empty()) canonical = a->ai_canonname;
        if (a->ai_family == AF_INET || a->ai_family == AF_INET6) out.push_back(from_native(a->ai_addr));
    }
    ::freeaddrinfo(list);
    return out.empty() ? int32_t(kHostNotFound) : int32_t(kOk);
}

int32_t reverse(const Address& a, std::string& out) {
    auto n = to_native(a);
    char text[1025];
    if (const int e = ::getnameinfo(n.get(), n.size, text, sizeof text, nullptr, 0, NI_NAMEREQD)) return resolver_error(e);
    out = text;
    return kOk;
}

int32_t service_port(const char* name, const char* protocol, uint16_t& port) {
    const servent* s = ::getservbyname(name, protocol);
    if (!s) return kTypeNotFound;
    port = uint16_t(s->s_port);
    return kOk;
}
bool service_name(uint16_t port, const char* protocol, std::string& out) {
    const servent* s = ::getservbyport(port, protocol);
    if (s) out = s->s_name;
    return s != nullptr;
}

}  // namespace nue::legacy::xone::net::host
