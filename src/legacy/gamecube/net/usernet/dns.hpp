// The name server that the guest is told of: the gateway's port 53. It asks the host's resolver, which decides by itself who else to ask.
#pragma once
#include "nue_legacy/host_sockets/resolver.hpp"
#include "usernet/link.hpp"

#include <list>
#include <memory>
#include <string>

namespace nue::legacy::gamecube::usernet {

constexpr uint16_t kDnsPort = 53;

class Dns {
public:
    explicit Dns(Link& link) : link_(link) {}
    void from_guest(uint16_t port, View query);
    void pump();
    void reset() { asked_.clear(); }
private:
    struct Asked { uint16_t port = 0; Bytes question; /* the query up to the end of its question */ std::unique_ptr<host_sockets::Lookup> lookup; };
    void answer(uint16_t port, View question, uint8_t result, std::span<const uint32_t> addresses);
    void answer(const Asked& asked);

    Link& link_;
    std::list<Asked> asked_;
};

}  // namespace nue::legacy::gamecube::usernet
