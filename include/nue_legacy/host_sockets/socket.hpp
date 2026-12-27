// The sockets of this machine, always non-blocking, with one set of errors whatever the host calls them. The network modules of PlayStation 3, Wii U, Wii and GameCube
// stand on this: each translates its console's structures, options and numbers, and decides who waits; none of them includes a header of the host.
//
//   Socket s = Socket::open(Type::Stream, false, reach);
//   if (s.connect(Address::ipv4(0x7F000001, 80)) == Error::InProgress) ...            // poll() says kWrite when it ended, take_error() how
#pragma once
#include "nue_legacy/host_sockets/address.hpp"

#include <span>
#include <vector>

namespace nue::legacy::host_sockets {

enum class Error : uint32_t {
    None, WouldBlock, InProgress, Already, Interrupted, Invalid, NotSocket, AddressRequired, AddressInUse, AddressNotAvailable, Access, MessageSize, Protocol, OptionNotSupported,
    NotSupported, FamilyNotSupported, NetworkDown, NetworkUnreachable, HostUnreachable, ConnectionReset, ConnectionAborted, ConnectionRefused, NotConnected, IsConnected, ShutDown,
    TimedOut, NoBuffers, TooManyFiles, NameNotFound, NameTryAgain, Unknown,
};
const char* name(Error error);

enum class Type : uint32_t { Stream, Datagram };
enum class Side : uint32_t { Receive, Send, Both };
enum class Option : uint32_t {                       // values are plain numbers: 0 or 1, bytes, hops, milliseconds
    ReuseAddress, Broadcast, KeepAlive, NoDelay, SendBuffer, ReceiveBuffer, Linger /* seconds, -1 off */, TimeToLive, TypeOfService, MulticastTimeToLive, MulticastLoop, InlineUrgent,
};
enum : uint32_t { kPeek = 1, kUrgentData = 2 };      // flags of send and receive

class Socket {                                       // moves, does not copy; closes when it goes
public:
    Socket() = default;
    ~Socket() { close(); }
    Socket(Socket&& other) noexcept : fd_(other.fd_), type_(other.type_), v6_(other.v6_), reach_(other.reach_) { other.fd_ = -1; }
    Socket& operator=(Socket&& other) noexcept;
    static Socket open(Type type, bool v6, Reach reach, Error* error = nullptr);       // not is_open(): `error` says why

    bool is_open() const { return fd_ != -1; }
    Type type() const { return type_; }
    void close();
    Error bind(const Address& address);              // with Reach::Machine "any address" becomes this machine's own
    Error connect(const Address& address);           // InProgress: it goes on. What reach forbids: NetworkUnreachable, and no packet leaves
    Error listen(int backlog);
    Error accept(Socket& out, Address& from);        // WouldBlock: nobody waits
    Error send(std::span<const uint8_t> data, uint32_t flags, size_t& sent, const Address* to = nullptr);
    Error receive(std::span<uint8_t> data, uint32_t flags, size_t& received, Address* from = nullptr);       // 0 bytes of a stream: the other side closed. MessageSize: a datagram was cut
    Error shut_down(Side side);
    Error set(Option option, int32_t value);
    Error get(Option option, int32_t& value) const;
    Error join(const Address& group, const Address& interface_address);                // multicast
    Error leave(const Address& group, const Address& interface_address);
    Error local(Address& out) const;
    Error peer(Address& out) const;
    size_t available() const;                        // bytes that can be read now
    Error take_error();                              // what went wrong since the last question
    intptr_t native() const { return fd_; }
private:
    intptr_t fd_ = -1;
    Type type_ = Type::Stream;
    bool v6_ = false;
    Reach reach_ = Reach::Machine;
};

enum : uint32_t { kRead = 1, kWrite = 2, kUrgent = 4, kFailed = 8 };
struct Poll { const Socket* socket = nullptr; uint32_t wanted = 0; uint32_t ready = 0; };
size_t poll(std::span<Poll> entries, int32_t milliseconds);        // how many are ready; 0 only looks, -1 waits for something

struct Interface { std::string name; Address address; uint32_t mask = 0; std::array<uint8_t, 6> mac{}; bool up = false, loopback = false; };
std::vector<Interface> interfaces();                 // of this machine, IPv4

}  // namespace nue::legacy::host_sockets
