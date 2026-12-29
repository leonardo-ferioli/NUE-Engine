// The way to the server: its name, its addresses one after the other, the connection, and TLS over it when the URL wants that. Never waits, except in wait().
#pragma once
#include "nue_legacy/host_sockets/resolver.hpp"
#include "nue_legacy/host_sockets/tls.hpp"

#include <chrono>

namespace nue::legacy::host_sockets::http {

using Clock = std::chrono::steady_clock;
using Time = Clock::time_point;

class Link {
public:
    enum class State : uint32_t { Resolving, Connecting, Handshake, Open, Failed };
    struct Target { std::string host; uint16_t port = 0; bool secure = false; TlsOptions tls; };
    // `limit`: when the connection has to be there; Time::max(): never.
    void start(Target target, Reach reach, Time limit);
    State state() const { return state_; }
    Error error() const { return error_; }                  // of a failed one: of the first address, which is the one that the name's owner prefers
    uint32_t verify_result() const { return verify_; }
    bool step();                                            // true: something moved, so ask again
    Error send(std::span<const uint8_t> data, size_t& sent);
    Error receive(std::span<uint8_t> data, size_t& received);
    void wait(bool to_send, Time until);                    // until step(), send() or receive() can go on, or that time
    void close();
private:
    void next_address(Error why);
    void begin_tls();
    void fail(Error e);
    Target target_;
    Reach reach_ = Reach::Machine;
    State state_ = State::Failed;
    Error error_ = Error::None;
    std::unique_ptr<Lookup> lookup_;
    std::vector<Address> addresses_;
    size_t next_ = 0;
    Time limit_{}, attempt_{};                              // for this address
    Socket socket_;
    std::unique_ptr<TlsSession> session_;                   // stands on socket_, so it goes first
    uint32_t verify_ = 0;
};

}  // namespace nue::legacy::host_sockets::http
