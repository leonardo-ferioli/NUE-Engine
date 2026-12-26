// Names of machines. Addresses written as numbers, "localhost" and this machine's own name are answered here; the rest goes to the system's resolver, when the
// title may go that far (NetworkConfig::reach).
#include "winsock/api.hpp"

#include <algorithm>
#include <cstdlib>

namespace nue::legacy::xone::net {
namespace {

enum : int32_t { kPassive = 1, kCanonicalName = 2, kNumericHost = 4, kNumericService = 8 };          // AI_
enum : int32_t { kPlainName = 1, kNameNumeric = 2, kNameRequired = 4, kServiceNumeric = 8, kDatagramService = 0x10 };     // NI_

bool same_name(const char* a, const std::string& b) {
    size_t i = 0;
    for (; a[i] && i < b.size(); ++i) if ((a[i] | 0x20) != (b[i] | 0x20)) return false;
    return !a[i] && i == b.size();
}

struct Found { std::vector<Address> addresses; std::string canonical; };
int32_t find_name(const char* name, int32_t family, bool numeric, bool loose, Found& out) {
    uint32_t v4, scope;
    uint8_t v6[16];
    if (loose ? parse_v4_loose(name, v4) : parse_v4(name, v4)) {
        if (family == kInet6) return kHostNotFound;
        out.addresses.push_back(Address::ipv4(swap32(v4)));
        out.canonical = name;
        return kOk;
    }
    if (parse_v6(name, v6, scope)) {
        if (family == kInet) return kHostNotFound;
        out.addresses.push_back(Address::ipv6(v6));
        out.addresses.back().scope = scope;
        out.canonical = name;
        return kOk;
    }
    if (numeric) return kHostNotFound;
    const bool own = same_name(name, network().host_name);
    if (own || same_name(name, "localhost")) {
        if (family != kInet) out.addresses.push_back(Address::loopback(kInet6));
        if (family != kInet6) out.addresses.push_back(Address::loopback(kInet));
        out.canonical = own ? network().host_name : "localhost";
        return kOk;
    }
    if (network().reach != Reach::Internet) return kHostNotFound;
    return host::resolve(name, family, out.addresses, out.canonical);
}

int32_t find_service(const char* service, int32_t type, bool numeric, uint16_t& port) {
    unsigned v = 0;
    const char* p = service;
    for (; *p >= '0' && *p <= '9' && v < 100000; ++p) v = v * 10 + unsigned(*p - '0');
    if (!*p) { port = swap16(uint16_t(v)); return kOk; }
    if (numeric) return kHostNotFound;
    return host::service_port(service, type == kDatagram ? "udp" : type == kStream ? "tcp" : nullptr, port);
}

struct Query { const char *node, *service; int32_t flags, family, type, protocol; };
int32_t look_up(Query& q, Found& found) {
    if (!q.node && !q.service) return kHostNotFound;
    if (q.family && q.family != kInet && q.family != kInet6) return kNoFamily;
    if (q.type < 0 || q.type > 5) return kNoSocketType;
    if (q.flags & kCanonicalName && !q.node) return kInvalid;
    uint16_t port = 0;
    if (q.service && *q.service) if (const int32_t e = find_service(q.service, q.type, q.flags & kNumericService, port)) return e;
    if (q.node && *q.node) { if (const int32_t e = find_name(q.node, q.family, q.flags & kNumericHost, false, found)) return e; }
    else {
        const bool any = !q.node && q.flags & kPassive;
        for (const int32_t f : {int32_t(kInet6), int32_t(kInet)}) if (!q.family || q.family == f) found.addresses.push_back(any ? Address::any(f) : Address::loopback(f));
    }
    for (Address& a : found.addresses) a.port = port;
    return found.addresses.empty() ? int32_t(kHostNotFound) : int32_t(kOk);
}

// Each entry of the list is one block: the structure, its address and, in the first, the name.
template <class Info, class Text> Info* make_list(const Query& q, const Found& found, const Text& canonical) {
    Info *first = nullptr, **link = &first;
    for (const Address& a : found.addresses) {
        const size_t name = !first && q.flags & kCanonicalName ? (canonical.size() + 1) * sizeof(canonical[0]) : 0;
        auto* block = static_cast<uint8_t*>(std::calloc(1, sizeof(Info) + 32 + name));
        auto* i = reinterpret_cast<Info*>(block);
        i->flags = name ? 4 : 0;
        i->family = a.family;
        i->type = q.type;
        i->protocol = q.protocol;
        i->size = uint64_t(a.size());
        i->address = block + sizeof(Info);
        std::memcpy(i->address, &a, size_t(a.size()));
        if (name) { i->canonical = reinterpret_cast<decltype(i->canonical)>(block + sizeof(Info) + 32); std::memcpy(i->canonical, canonical.c_str(), name); }
        *link = i;
        link = &i->next;
    }
    return first;
}
template <class Info> void free_list(Info* list) { while (list) { Info* next = list->next; std::free(list); list = next; } }
int32_t answer(int32_t e) { if (e) kernel::set_last_error(uint32_t(e)); return e; }

// gethostbyname: one block per thread, until the next call.
struct HostBlock { HostEntry entry; std::string name; std::vector<Address> addresses; std::vector<char*> list; char* aliases[1]; };
HostEntry* fill(HostBlock& b, int32_t family) {
    b.list.clear();
    for (Address& a : b.addresses) b.list.push_back(family == kInet6 ? reinterpret_cast<char*>(a.v6) : reinterpret_cast<char*>(&a.v4));
    b.list.push_back(nullptr);
    b.aliases[0] = nullptr;
    b.entry = {b.name.data(), b.aliases, int16_t(family), int16_t(family == kInet6 ? 16 : 4), b.list.data()};
    return &b.entry;
}
HostBlock& host_block() { static thread_local HostBlock b; return b; }

}  // namespace

int32_t gethostname(char* name, int32_t size) {
    if (!ready()) return -1;
    const std::string& own = network().host_name;
    if (!name || size <= int32_t(own.size())) return result(kFault);
    std::memcpy(name, own.c_str(), own.size() + 1);
    return 0;
}
HostEntry* gethostbyname(const char* name) {
    if (!ready()) return nullptr;
    Found found;
    if (const int32_t e = find_name(name && *name ? name : network().host_name.c_str(), kInet, false, true, found)) { result(e); return nullptr; }
    HostBlock& b = host_block();
    b.name = found.canonical;
    b.addresses = std::move(found.addresses);
    return fill(b, kInet);
}
HostEntry* gethostbyaddr(const void* address, int32_t size, int32_t family) {
    if (!ready()) return nullptr;
    if ((family != kInet && family != kInet6) || !address || size < (family == kInet ? 4 : 16)) { result(kFault); return nullptr; }
    Address a = Address::any(family);
    if (family == kInet6) std::memcpy(a.v6, address, 16); else std::memcpy(&a.v4, address, 4);
    std::string name;
    if (reachable(a, Reach::Machine)) name = network().host_name;
    else if (const int32_t e = network().reach == Reach::Internet ? host::reverse(a, name) : int32_t(kHostNotFound)) { result(e); return nullptr; }
    HostBlock& b = host_block();
    b.name = std::move(name);
    b.addresses.assign(1, a);
    return fill(b, family);
}

int32_t getaddrinfo(const char* node, const char* service, const AddressInfo* hints, AddressInfo** out) {
    if (out) *out = nullptr;
    if (!ready()) return kNotInitialised;
    Query q{node, service, hints ? hints->flags : 0, hints ? hints->family : 0, hints ? hints->type : 0, hints ? hints->protocol : 0};
    Found found;
    if (const int32_t e = look_up(q, found)) return answer(e);
    *out = make_list<AddressInfo>(q, found, found.canonical);
    return kOk;
}
void freeaddrinfo(AddressInfo* list) { free_list(list); }
int32_t GetAddrInfoW(const char16_t* node, const char16_t* service, const AddressInfoW* hints, AddressInfoW** out) {
    if (out) *out = nullptr;
    if (!ready()) return kNotInitialised;
    const std::string n = node ? kernel::utf8(node) : "", s = service ? kernel::utf8(service) : "";
    Query q{node ? n.c_str() : nullptr, service ? s.c_str() : nullptr, hints ? hints->flags : 0, hints ? hints->family : 0, hints ? hints->type : 0, hints ? hints->protocol : 0};
    Found found;
    if (const int32_t e = look_up(q, found)) return answer(e);
    *out = make_list<AddressInfoW>(q, found, kernel::utf16(found.canonical));
    return kOk;
}
void FreeAddrInfoW(AddressInfoW* list) { free_list(list); }

int32_t getnameinfo(const void* address, int32_t size, char* node, uint32_t node_size, char* service, uint32_t service_size, int32_t flags) {
    if (!ready()) return kNotInitialised;
    uint16_t family = 0;
    if (address && size >= 2) std::memcpy(&family, address, 2);
    Address a;
    if (const int32_t e = read_address(address, size, family, a)) return answer(e);
    if (family != kInet && family != kInet6) return answer(kNoFamily);
    if ((!node || !node_size) && (!service || !service_size)) return kOk;
    const auto give = [](const std::string& t, char* out, uint32_t room) -> int32_t {
        if (!out || !room) return kOk;
        if (t.size() >= room) return 122;                   // ERROR_INSUFFICIENT_BUFFER
        std::memcpy(out, t.c_str(), t.size() + 1);
        return kOk;
    };
    std::string text;
    if (service && service_size) {
        if (flags & kServiceNumeric || !host::service_name(a.port, flags & kDatagramService ? "udp" : "tcp", text)) text = std::to_string(swap16(a.port));
        if (const int32_t e = give(text, service, service_size)) return answer(e);
    }
    if (node && node_size) {
        const std::string number = family == kInet6 ? text_v6(a.v6, a.scope) : text_v4(a.v4);
        text = number;
        if (!(flags & kNameNumeric)) {
            int32_t e = kOk;
            if (reachable(a, Reach::Machine) && !a.is_any()) text = network().host_name;
            else e = network().reach == Reach::Internet ? host::reverse(a, text) : int32_t(kHostNotFound);
            if (e) { if (flags & kNameRequired) return answer(kHostNotFound); text = number; }
        }
        if (const int32_t e = give(text, node, node_size)) return answer(e);
    }
    return kOk;
}

}  // namespace nue::legacy::xone::net
