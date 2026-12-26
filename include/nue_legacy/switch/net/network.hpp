// The network of the Switch: sockets with the console's structures and numbers over those of the host, names, and whether there is a connection. Nothing here speaks to
// Nintendo's servers: titles are told that there is no account for them.
#pragma once
#include <array>
#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <vector>

namespace nue::legacy::nx {

class Host;

enum class Reach { Nothing, Machine, LocalNetwork, Internet };                              // how far a title gets
struct SocketAddress { bool v6 = false; uint16_t port = 0; std::array<uint8_t, 16> bytes{}; uint32_t scope = 0; };         // v4: the first four bytes, in network order

// The console's (FreeBSD's) numbers in, its errors out: a negative answer is -errno.
class Sockets {
public:
    static std::unique_ptr<Sockets> create(Reach reach);
    virtual ~Sockets() = default;
    virtual int32_t socket(int32_t family, int32_t type, int32_t protocol) = 0;
    virtual int32_t close(int32_t s) = 0;
    virtual int32_t bind(int32_t s, const SocketAddress& a) = 0;
    virtual int32_t connect(int32_t s, const SocketAddress& a) = 0;
    virtual int32_t listen(int32_t s, int32_t backlog) = 0;
    virtual int32_t accept(int32_t s, SocketAddress& from) = 0;
    virtual int64_t send(int32_t s, std::span<const uint8_t> bytes, int32_t flags, const SocketAddress* to) = 0;
    virtual int64_t receive(int32_t s, std::span<uint8_t> bytes, int32_t flags, SocketAddress* from) = 0;
    virtual int32_t shutdown(int32_t s, int32_t how) = 0;
    virtual int32_t name(int32_t s, bool peer, SocketAddress& a) = 0;
    virtual int32_t get_option(int32_t s, int32_t level, int32_t option, std::vector<uint8_t>& value) = 0;
    virtual int32_t set_option(int32_t s, int32_t level, int32_t option, std::span<const uint8_t> value) = 0;
    virtual int32_t control(int32_t s, int32_t command, int32_t argument) = 0;
    struct Poll { int32_t socket = -1; int16_t wanted = 0, ready = 0; };
    virtual int32_t poll(std::span<Poll> sockets, int32_t milliseconds) = 0;
    virtual int32_t resolve(const std::string& name, std::vector<SocketAddress>& addresses) = 0;       // the console's EAI_ numbers
};

// nue_legacy_switch_net_guest: the services bsd:u, bsd:s, sfdnsres, nifm:u, ssl, nsd:u, and nn::socket by symbol. Before System::create().
void add_network(Host& host, Sockets& sockets);

}  // namespace nue::legacy::nx
