// How a connection begins and ends, and what a segment of the guest does to it. The bytes are in flow.cpp.
#include "usernet/tcp/connection.hpp"

#include <algorithm>
#include <utility>

namespace nue::legacy::gamecube::usernet {
using host_sockets::Error;
using host_sockets::Option;
using host_sockets::Socket;
namespace {
constexpr uint16_t kOurLongest = uint16_t(kMtu - 40);
constexpr uint64_t kLastMoment = 2000000;                    // microseconds
}  // namespace

Connection::Connection(Link& link, const Ends& ends) : link_(link), ends_(ends) {
    // Where the numbers begin moves with time, so that a segment of an old connection between the same ports is not taken for one of this.
    first_ = uint32_t(link.clock().now() / 16) + (uint32_t(ends.other_port) << 16 | ends.guest_port) * 0x9E3779B1u;
    heard_ = next_ = highest_ = first_++;                    // the first number is the SYN's
    since_ = link.clock().now();
}

void Connection::ask(const Segment& syn) {
    first_expected_ = expected_ = syn.sequence + 1;
    if (syn.longest) longest_ = std::min(syn.longest, kOurLongest);
    edge_ = first_ + syn.window;
    Error e;
    socket_ = Socket::open(host_sockets::Type::Stream, false, link_.place().reach, &e);
    if (e == Error::None) {
        socket_.set(Option::NoDelay, 1);                     // the guest has already decided what goes together
        e = socket_.connect(link_.place().outside(ends_.other, ends_.other_port));
    }
    if (e == Error::None) return answered();
    if (e == Error::InProgress) return;
    if (e != Error::ConnectionRefused && link_.seen().first(kSeenTcp | 0x100 | uint32_t(e))) GAMECUBE_NET_LOG(NUE_LOG_INFO, "network: a connection of the game is refused: %s", host_sockets::name(e));
    refuse();
}
void Connection::answered() {
    state_ = State::Answered;
    since_ = link_.clock().now();
    send(kSyn | kAck, heard_);
    next_ = highest_ = first_;
}
void Connection::refuse() {
    next_ = 0;                                               // the guest has no number of ours
    fail();
}

void Connection::offer(Socket socket) {
    socket_ = std::move(socket);
    socket_.set(Option::NoDelay, 1);
    state_ = State::Offered;
    send(kSyn, heard_);
    next_ = highest_ = first_;
}

void Connection::fail() {
    send(kRst | kAck, next_);
    reset();
}
void Connection::reset() {
    if (socket_.is_open()) {
        socket_.set(Option::Linger, 0);
        socket_.close();
    }
    state_ = State::Over;
}

uint16_t Connection::window() const {
    constexpr size_t kRoom = 32768;
    return uint16_t(kRoom - std::min(to_host_.size(), kRoom));
}

void Connection::send(uint8_t flags, uint32_t sequence, View data) {
    Segment s;
    s.from = ends_.other_port;
    s.to = ends_.guest_port;
    s.sequence = sequence;
    s.acknowledged = flags & kAck ? expected_ : 0;
    s.flags = flags;
    s.window = flags & kRst ? uint16_t(0) : window();
    s.longest = flags & kSyn ? kOurLongest : uint16_t(0);
    s.data = data;
    narrow_ = s.window < kOurLongest;
    link_.send(ends_.other, link_.guest(), kTcp, write(s, ends_.other, link_.guest()));
}

void Connection::take(const Segment& s) {
    tries_ = 0;                                              // it is there, whatever it says
    switch (state_) {
    case State::Over: return;
    case State::Asking:                                      // a SYN once more: the answer is on its way. Anything else would be about an answer it did not get
        if (s.flags & kRst) reset();
        return;
    case State::Offered:
        if (s.flags & kRst) return reset();                  // nobody listens there
        if ((s.flags & (kSyn | kAck)) != (kSyn | kAck) || s.acknowledged != first_) return;
        first_expected_ = expected_ = s.sequence + 1;
        if (s.longest) longest_ = std::min(s.longest, kOurLongest);
        state_ = State::Open;
        heard(s.acknowledged, s.window);
        acknowledge();
        return flow();
    case State::Ended:
        if (s.flags & kRst) state_ = State::Over;
        else if (s.length()) acknowledge();                  // it did not hear that we have heard
        return;
    case State::Answered: case State::Open: break;
    }
    if (s.flags & kRst) {
        if (s.sequence - expected_ <= window()) reset();     // else it is not about this connection
        return;
    }
    if (s.flags & kSyn) {                                    // the same as the first: it did not hear us
        if (state_ == State::Answered) send(kSyn | kAck, heard_);
        else acknowledge();
        return;
    }
    if (!(s.flags & kAck)) return;
    if (after(s.acknowledged, highest_)) return acknowledge();                   // of something that was never said
    if (!before(s.acknowledged, heard_)) heard(s.acknowledged, s.window);
    if (state_ == State::Answered) {
        if (heard_ != first_) return;
        state_ = State::Open;
    }
    if (s.flags & kUrg && link_.seen().first(kSeenTcp | 1)) GAMECUBE_NET_LOG(NUE_LOG_WARN, "network: the game sends urgent data over TCP: it goes with the rest");
    if (s.length()) take_data(s);
    else if (s.sequence != expected_) acknowledge();         // "are you still there?"
    flow();
}

void Connection::heard(uint32_t acknowledged, uint16_t window) {
    if (acknowledged != heard_) since_ = link_.clock().now();
    heard_ = acknowledged;
    if (before(next_, acknowledged)) next_ = acknowledged;
    edge_ = acknowledged + window;
    if (!after(acknowledged, first_)) return;
    const uint32_t n = acknowledged - first_, bytes = uint32_t(std::min<size_t>(n, from_host_.size()));
    from_host_.erase(from_host_.begin(), from_host_.begin() + std::ptrdiff_t(bytes));
    first_ += bytes;
    if (n > bytes) guest_knows_ = true;                      // one more than there were bytes: the end
}

void Connection::pump() {
    const uint64_t now = link_.clock().now();
    if (state_ == State::Asking) {
        host_sockets::Poll p{&socket_, host_sockets::kWrite};
        host_sockets::poll({&p, 1}, 0);
        if (!p.ready) return;
        const Error e = socket_.take_error();
        if (e != Error::None) return refuse();
        return answered();
    }
    if (state_ == State::Ended && now - since_ >= link_.clock().microseconds(kLastMoment)) state_ = State::Over;
    if (state_ == State::Ended || state_ == State::Over) return;
    if (state_ == State::Open) {
        if (!to_host_.empty() || (guest_ended_ && !host_told_)) to_host();
        if (state_ != State::Open) return;
        if (narrow_ && window() >= 2 * kOurLongest) acknowledge();
        flow();
        if (state_ != State::Open) return;
    }
    say_again();
}

}  // namespace nue::legacy::gamecube::usernet
