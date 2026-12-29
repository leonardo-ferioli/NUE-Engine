// The sockets of this machine, always non-blocking, with one set of errors whatever the host calls them. The network modules of PlayStation 3, Wii U, Wii and GameCube
// stand on this: each translates its console's structures, options and numbers, and decides who waits; none of them includes a header of the host.
//
//   Socket s = Socket::open(Type::Stream, false, reach);
//   if (s.connect(Address::ipv4(0x7F000001, 80)) == Error::InProgress) ...            // poll() says kWrite when it ended, take_error() how
//
// Where the systems differ, the answers are those of BSD, which the consoles' libraries come from (src/legacy/host_sockets/README.md has the list). One thread may send
// while another receives and a third polls; everything else about one socket, and above all close(), is for one thread at a time: end the others' poll() first (wake.hpp).
#pragma once
#include "nue_legacy/host_sockets/address.hpp"

#include <cstddef>
#include <span>
#include <vector>

namespace nue::legacy::host_sockets {

enum class Error : uint32_t {
    None, WouldBlock, InProgress, Already, Interrupted, Invalid, NotSocket, AddressRequired, AddressInUse, AddressNotAvailable, Access, MessageSize, Protocol, OptionNotSupported,
    NotSupported, FamilyNotSupported, NetworkDown, NetworkUnreachable, HostUnreachable, ConnectionReset, ConnectionAborted, ConnectionRefused, NotConnected, IsConnected, ShutDown,
    TimedOut, NoBuffers, TooManyFiles, NameNotFound, NameTryAgain, TlsFailed /* no provider, or no agreement with the other side */, Unknown,
};
const char* name(Error error);                      // "WouldBlock"

enum class Type : uint32_t { Stream, Datagram };
enum class Side : uint32_t { Receive, Send, Both };
enum class Option : uint32_t {                       // values are plain numbers: 0 or 1, bytes, hops, milliseconds
    ReuseAddress, Broadcast, KeepAlive, NoDelay, SendBuffer, ReceiveBuffer, Linger /* seconds, -1 off */, TimeToLive, TypeOfService, MulticastTimeToLive, MulticastLoop, InlineUrgent,
    ReusePort,
};
enum : uint32_t { kPeek = 1, kUrgentData = 2 };      // flags of send and receive

class Socket {                                       // moves, does not copy; closes when it goes
public:
    Socket() = default;
    ~Socket() { close(); }
    Socket(Socket&& other) noexcept { take(other); }
    Socket& operator=(Socket&& other) noexcept;
    static Socket open(Type type, bool v6, Reach reach, Error* error = nullptr);       // not is_open(): `error` says why. An IPv6 one speaks to IPv4 addresses as well

    bool is_open() const { return fd_ != -1; }
    Type type() const { return type_; }
    void close();                                    // never waits. What was sent still goes out, unless Linger is 0: then the other side gets a reset
    Error bind(const Address& address);              // with Reach::Machine "any address" becomes this machine's own, and local() says so
    Error connect(const Address& address);           // InProgress: it goes on. What reach forbids: NetworkUnreachable, and no packet leaves. "Any address" is this machine
    Error listen(int backlog);                       // without bind(): at a port of the system's choice
    Error accept(Socket& out, Address& from);        // WouldBlock: nobody waits
    Error send(std::span<const uint8_t> data, uint32_t flags, size_t& sent, const Address* to = nullptr);
    Error receive(std::span<uint8_t> data, uint32_t flags, size_t& received, Address* from = nullptr);       // 0 bytes of a stream: the other side closed. MessageSize: a datagram was cut
    Error shut_down(Side side);
    Error set(Option option, int32_t value);
    Error get(Option option, int32_t& value) const;
    Error join(const Address& group, const Address& interface_address);                // multicast. With Reach::Machine: a group where nobody else is
    Error leave(const Address& group, const Address& interface_address);
    Error send_multicast_through(const Address& interface_address);                    // the interface that multicast datagrams leave by; IPv6: its scope
    Error local(Address& out) const;
    Error peer(Address& out) const;
    size_t available() const;                        // bytes that the next receive() can give: of a stream all that arrived, of datagrams the first one
    Error take_error();                              // what went wrong since the last question
    intptr_t native() const { return fd_; }
private:
    friend struct Inside;                            // src/legacy/host_sockets/system/platform.hpp
    enum class Phase : uint8_t { Fresh, Listening, Connecting, Connected, Failed };
    void take(Socket& other) noexcept;
    Error bind_for(const Address& destination);
    Error talkable();
    intptr_t fd_ = -1;
    Type type_ = Type::Stream;
    bool v6_ = false;
    Reach reach_ = Reach::Machine;
    Phase phase_ = Phase::Fresh;
    bool bound_ = false;
    uint8_t type_of_service_ = 0;                    // what this host would not keep, or keep differently
    uint32_t kept_ = 0;
    int32_t linger_ = -1;
};

enum : uint32_t { kRead = 1, kWrite = 2, kUrgent = 4, kFailed = 8 };
struct Poll { const Socket* socket = nullptr; uint32_t wanted = 0; uint32_t ready = 0; };
// How many are ready; 0 only looks, -1 waits for something. `ready` has what was wanted, and kFailed unasked: an error to be taken, or a socket that is not open. A stream
// that neither listens nor connects is never ready, and when there is nothing but those to wait for, -1 returns 0 at once. One whose connection failed is ready for
// both directions, and tells whoever tries that it is not connected.
size_t poll(std::span<Poll> entries, int32_t milliseconds);

struct Interface {
    std::string name;
    Address address;
    uint32_t mask = 0;
    std::array<uint8_t, 6> mac{};                    // zeros: the system does not tell (Android, iOS)
    bool up = false, loopback = false;
    uint32_t gateway = 0;                            // 0: none, or the system does not tell (Android, macOS, iOS)
};
std::vector<Interface> interfaces();                 // of this machine, IPv4: first the one that leads outside, last the loopback
std::vector<Address> name_servers();                 // that this machine asks. Empty: none, or the system does not tell (Android, iOS)

}  // namespace nue::legacy::host_sockets
