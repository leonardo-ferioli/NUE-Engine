// The bytes of a connection, both ways.
#include "usernet/tcp/connection.hpp"

#include <algorithm>

namespace nue::legacy::gamecube::usernet {
using host_sockets::Error;
namespace {
constexpr size_t kKept = 65536;                              // taken from the host before the guest has heard it
constexpr uint64_t kPatience = 1000000;                      // microseconds until something is said again; twice as long each time
constexpr uint32_t kMostTries = 8;
}  // namespace

void Connection::take_data(const Segment& s) {
    if (after(s.sequence, expected_)) return acknowledge();  // something before it was lost. The guest sends all of it again, so nothing is kept
    const uint32_t old = expected_ - s.sequence;
    if (old > s.data.size() || guest_ended_) return acknowledge();
    const View fresh = s.data.subspan(old);
    const size_t n = std::min<size_t>(fresh.size(), window());
    put(to_host_, fresh.first(n));
    expected_ += uint32_t(n);
    if (n == fresh.size() && s.flags & kFin) {
        ++expected_;
        guest_ended_ = true;
    }
    to_host();
    if (state_ == State::Open) acknowledge();
}

void Connection::to_host() {
    size_t done = 0;
    while (done < to_host_.size()) {
        size_t n = 0;
        const Error e = socket_.send(View(to_host_).subspan(done), 0, n);
        if (e == Error::WouldBlock) break;
        if (e != Error::None) return fail();                 // nobody reads there any more
        done += n;
    }
    to_host_.erase(to_host_.begin(), to_host_.begin() + std::ptrdiff_t(done));
    if (to_host_.empty() && guest_ended_ && !host_told_) {
        socket_.shut_down(host_sockets::Side::Send);         // the other half goes on
        host_told_ = true;
    }
}

void Connection::from_host() {
    uint8_t room[4096];
    while (!host_ended_ && from_host_.size() < kKept) {
        size_t n = 0;
        const Error e = socket_.receive(room, 0, n);
        if (e == Error::WouldBlock) return;
        if (e != Error::None) return fail();
        if (!n) host_ended_ = true;
        put(from_host_, View(room, n));
    }
}

void Connection::to_guest() {
    const uint32_t end = first_ + uint32_t(from_host_.size());
    while (before(next_, end) && before(next_, edge_) && link_.room()) {
        const uint32_t n = std::min({end - next_, edge_ - next_, uint32_t(longest_)});
        send(uint8_t(kAck | (next_ + n == end ? kPsh : 0)), next_, View(from_host_).subspan(next_ - first_, n));
        next_ += n;
    }
    if (host_ended_ && !guest_told_ && next_ == end && link_.room()) {
        send(kFin | kAck, next_++);
        guest_told_ = true;
    }
    if (after(next_, highest_)) highest_ = next_;
}

void Connection::flow() {
    if (state_ != State::Open) return;
    from_host();
    if (state_ != State::Open) return;
    to_guest();
    if (guest_knows_ && host_told_) {
        socket_.close();
        state_ = State::Ended;
        since_ = link_.clock().now();
    }
}

// The cable loses nothing, but the guest's driver may: it has only so much room. What was not acknowledged for a while goes out once more, from there on.
void Connection::say_again() {
    const uint64_t now = link_.clock().now();
    const bool shut = state_ == State::Open && !from_host_.empty() && !before(next_, edge_);         // it has said that it has no room, and may have said otherwise since
    if (next_ == heard_ && !shut) { since_ = now; return; }
    if (now - since_ < link_.clock().microseconds(kPatience) << std::min(tries_, 5u)) return;
    since_ = now;
    if (++tries_ > kMostTries) {
        if (link_.seen().first(kSeenTcp | 2)) GAMECUBE_NET_LOG(NUE_LOG_INFO, "network: the game does not answer on a TCP connection any more: it is cut");
        return fail();
    }
    if (state_ == State::Answered) return send(kSyn | kAck, heard_);
    if (state_ == State::Offered) return send(kSyn, heard_);
    next_ = heard_;
    if (!guest_knows_) guest_told_ = false;
    if (!from_host_.empty() && !before(next_, edge_)) {      // one byte, which has to be answered
        send(kAck, next_, View(from_host_).first(1));
        ++next_;
        if (after(next_, highest_)) highest_ = next_;
        return;
    }
    to_guest();
}

}  // namespace nue::legacy::gamecube::usernet
