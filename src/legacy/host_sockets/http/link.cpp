// From a name to a connection that carries bytes.
#include "http/link.hpp"

#include "nue/core.h"

#include <algorithm>
#include <atomic>
#include <utility>

namespace nue::legacy::host_sockets::http {
namespace {
// A TLS session does not say which direction it waits for, so it is asked again after this long at most.
constexpr auto kTlsStep = std::chrono::milliseconds(10);
constexpr auto kPatience = std::chrono::seconds(20);        // with one address when there are others and no limit

int milliseconds_until(Time t) {
    if (t == Time::max()) return -1;
    const auto left = std::chrono::ceil<std::chrono::milliseconds>(t - Clock::now()).count();
    return int(std::clamp<int64_t>(left, 0, 0x7FFFFFFF));
}
}  // namespace

void Link::start(Target target, Reach reach, Time limit) {
    target_ = std::move(target);
    reach_ = reach;
    limit_ = limit;
    state_ = State::Resolving;
    lookup_ = look_up(target_.host, reach);
}

void Link::fail(Error e) {
    close();
    state_ = State::Failed;
    error_ = e;
}
void Link::close() {
    if (session_) session_->close();
    session_.reset();
    socket_.close();
    lookup_.reset();
}

bool Link::step() {
    switch (state_) {
    case State::Resolving: {
        if (!lookup_->done()) break;
        const Resolved answer = lookup_->result();
        lookup_.reset();
        if (answer.error != Error::None) { fail(answer.error); return true; }
        addresses_ = answer.addresses;
        next_address(Error::None);
        return true;
    }
    case State::Connecting: {
        Poll p{&socket_, kWrite};
        if (!poll({&p, 1}, 0)) {
            if (Clock::now() < attempt_) break;
            next_address(Error::TimedOut);
            return true;
        }
        if (const Error e = socket_.take_error(); e != Error::None) next_address(e);
        else if (target_.secure) begin_tls();
        else state_ = State::Open;
        return true;
    }
    case State::Handshake: {
        const Error e = session_->handshake();
        if (e == Error::InProgress || e == Error::WouldBlock) break;
        verify_ = session_->verify_result();
        if (e == Error::None) state_ = State::Open;
        else fail(e);
        return true;
    }
    default: break;
    }
    if (state_ < State::Open && Clock::now() >= limit_) { fail(Error::TimedOut); return true; }
    return false;
}

void Link::next_address(Error why) {
    if (error_ == Error::None) error_ = why;
    while (next_ < addresses_.size()) {
        Address to = addresses_[next_++];
        to.port = target_.port;
        Error e;
        socket_ = Socket::open(Type::Stream, to.v6, reach_, &e);
        if (e == Error::None) {
            socket_.set(Option::NoDelay, 1);                // a request is written in two pieces, and the second would wait for the server to confirm the first
            e = socket_.connect(to);
        }
        if (e == Error::None || e == Error::InProgress) {
            const auto now = Clock::now();
            const size_t others = addresses_.size() - next_;       // they get their part of the time too
            attempt_ = !others ? Time::max() : limit_ == Time::max() ? now + kPatience : now + (limit_ - now) / int64_t(others + 1);
            state_ = State::Connecting;
            return;
        }
        if (error_ == Error::None) error_ = e;
    }
    fail(error_ == Error::None ? Error::NameNotFound : error_);
}

void Link::begin_tls() {
    TlsProvider* const provider = tls_provider();
    if (!provider) {
        static std::atomic<bool> told{false};
        if (!told.exchange(true)) nue_log_write(NUE_LOG_WARN, "host_sockets", nullptr, 0, "a secure connection was asked for and nobody gave a TLS provider (set_tls_provider): it fails like a handshake");
        return fail(Error::TlsFailed);
    }
    if (target_.tls.server_name.empty()) target_.tls.server_name = target_.host;
    session_ = provider->connect(socket_, target_.tls);
    if (!session_) return fail(Error::TlsFailed);
    state_ = State::Handshake;
}

Error Link::send(std::span<const uint8_t> data, size_t& sent) { return session_ ? session_->send(data, sent) : socket_.send(data, 0, sent); }
Error Link::receive(std::span<uint8_t> data, size_t& received) { return session_ ? session_->receive(data, received) : socket_.receive(data, 0, received); }

void Link::wait(bool to_send, Time until) {
    if (state_ < State::Open) until = std::min(until, limit_);
    if (state_ == State::Resolving) { lookup_->wait(uint32_t(milliseconds_until(until))); return; }
    if (state_ == State::Connecting) until = std::min(until, attempt_);
    if (session_) until = std::min(until, Clock::now() + kTlsStep);
    Poll p{&socket_, session_ ? kRead : state_ == State::Connecting ? kWrite : to_send ? kRead | kWrite : kRead};
    poll({&p, 1}, milliseconds_until(until));
}

}  // namespace nue::legacy::host_sockets::http
