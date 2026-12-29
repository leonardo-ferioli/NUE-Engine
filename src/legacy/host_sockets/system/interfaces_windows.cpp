// The interfaces of Windows.
#include "system/platform.hpp"

#if defined(_WIN32)
#include "system/adapters.hpp"

#include <algorithm>
#include <cstring>
#include <iphlpapi.h>

namespace nue::legacy::host_sockets {
namespace {
class Adapters {
public:
    explicit Adapters(ULONG family) {
        ULONG size = 16384;
        for (int i = 0; i < 4; ++i) {                       // adapters may come while we ask
            room_.resize(size / sizeof(uint64_t) + 1);
            const ULONG r = ::GetAdaptersAddresses(family, GAA_FLAG_SKIP_ANYCAST | GAA_FLAG_SKIP_MULTICAST | GAA_FLAG_INCLUDE_GATEWAYS, nullptr, get(), &size);
            if (r == ERROR_SUCCESS) { there_ = true; return; }
            if (r != ERROR_BUFFER_OVERFLOW) return;
        }
    }
    const IP_ADAPTER_ADDRESSES* first() { return there_ ? get() : nullptr; }
private:
    IP_ADAPTER_ADDRESSES* get() { return reinterpret_cast<IP_ADAPTER_ADDRESSES*>(room_.data()); }
    std::vector<uint64_t> room_;
    bool there_ = false;
};
std::string utf8(const wchar_t* text) {
    const int size = ::WideCharToMultiByte(CP_UTF8, 0, text, -1, nullptr, 0, nullptr, nullptr);
    if (size <= 1) return {};
    std::string s(size_t(size), '\0');
    ::WideCharToMultiByte(CP_UTF8, 0, text, -1, s.data(), size, nullptr, nullptr);
    s.pop_back();
    return s;
}
}  // namespace

std::vector<Interface> interfaces() {
    std::vector<Interface> list;
    if (host::start() != Error::None) return list;
    Adapters all(AF_INET);
    for (const auto* a = all.first(); a; a = a->Next) {
        for (const auto* u = a->FirstUnicastAddress; u; u = u->Next) {
            Interface x;
            x.name = utf8(a->FriendlyName);
            x.address = host::from_native(u->Address.lpSockaddr);
            x.address.port = 0;
            const unsigned bits = std::min<unsigned>(u->OnLinkPrefixLength, 32);
            x.mask = bits ? ~0u << (32 - bits) : 0;
            if (a->PhysicalAddressLength == 6) std::copy_n(a->PhysicalAddress, 6, x.mac.begin());
            x.up = a->OperStatus == IfOperStatusUp;
            x.loopback = a->IfType == IF_TYPE_SOFTWARE_LOOPBACK;
            if (a->FirstGatewayAddress) x.gateway = host::from_native(a->FirstGatewayAddress->Address.lpSockaddr).ipv4();
            list.push_back(std::move(x));
        }
    }
    host::sort_by_use(list);
    return list;
}

std::vector<Address> name_servers() {
    std::vector<Address> list;
    if (host::start() != Error::None) return list;
    Adapters all(AF_UNSPEC);
    for (const auto* a = all.first(); a; a = a->Next) {
        if (a->OperStatus != IfOperStatusUp) continue;
        for (const auto* d = a->FirstDnsServerAddress; d; d = d->Next) {
            Address x = host::from_native(d->Address.lpSockaddr);
            x.port = 0;
            if (x.v6 && x.bytes[0] == 0xFE && (x.bytes[1] & 0xC0) == 0xC0) continue;       // fec0::1 to 3, which Windows puts where nobody named one
            if (std::find(list.begin(), list.end(), x) == list.end()) list.push_back(x);
        }
    }
    return list;
}

}  // namespace nue::legacy::host_sockets
#endif
