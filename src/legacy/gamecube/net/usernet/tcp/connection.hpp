// One TCP connection. The guest speaks TCP with us, and we speak through a socket of the host with the other side, whose TCP is the host's business. Between the two
// are two buffers: what the guest has sent and the host has not taken, and what the host has given and the guest has not acknowledged.
#pragma once
#include "usernet/link.hpp"
#include "usernet/tcp/segment.hpp"

namespace nue::legacy::gamecube::usernet {

class Connection {
public:
    struct Ends { uint32_t other = 0; uint16_t other_port = 0, guest_port = 0; bool operator==(const Ends&) const = default; };
    Connection(Link& link, const Ends& ends);
    Connection(const Connection&) = delete;
    Connection& operator=(const Connection&) = delete;

    void ask(const Segment& syn);                            // the guest wants it
    void offer(host_sockets::Socket socket);                 // somebody outside does
    void take(const Segment& segment);                       // the guest says something about it
    void pump();                                             // the host may have something, and what the guest has not heard is said again
    void reset();                                            // it ends at once: the other side is told, the guest knows

    const Ends& ends() const { return ends_; }
    bool over() const { return state_ == State::Over; }
    bool began_with(uint32_t sequence) const { return state_ != State::Offered && first_expected_ == sequence + 1; }
private:
    enum class State : uint32_t {
        Asking,                                              // the host's socket connects; the guest waits
        Answered,                                            // we have said yes and wait for the guest to hear it
        Offered,                                             // we ask the guest
        Open,
        Ended,                                               // both sides have finished. A moment more, for a guest that did not hear our last word
        Over,
    };
    void answered();
    void refuse();                                           // no such connection: the guest is told
    void fail();                                             // it breaks: the guest is told
    void send(uint8_t flags, uint32_t sequence, View data = {});
    void acknowledge() { send(kAck, next_); }
    void heard(uint32_t acknowledged, uint16_t window);
    void take_data(const Segment& segment);
    void to_host();
    void from_host();
    void to_guest();
    void flow();                                             // from the host to the guest, as far as it goes
    void say_again();
    uint16_t window() const;

    Link& link_;
    Ends ends_;
    host_sockets::Socket socket_;
    State state_ = State::Asking;

    // From the guest to the host.
    Bytes to_host_;
    uint32_t expected_ = 0, first_expected_ = 0;             // the sequence number that comes next, and the one that came first
    bool guest_ended_ = false, host_told_ = false;           // its last byte is here; the host knows
    bool narrow_ = false;                                    // the guest was told that there is hardly any room

    // From the host to the guest.
    Bytes from_host_;                                        // from `first_` on
    uint32_t first_ = 0, heard_ = 0, next_ = 0, highest_ = 0;                    // acknowledged up to; to be sent next; sent at most
    uint32_t edge_ = 0;                                      // the guest has room up to here
    uint16_t longest_ = 536;                                 // of a segment, when the guest does not say
    bool host_ended_ = false, guest_told_ = false, guest_knows_ = false;         // no more will come; that was sent; that was acknowledged

    uint64_t since_ = 0;                                     // when the guest last made progress, or had nothing to do
    uint32_t tries_ = 0;
};

}  // namespace nue::legacy::gamecube::usernet
