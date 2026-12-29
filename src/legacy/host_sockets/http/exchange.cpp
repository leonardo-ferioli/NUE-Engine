// HttpExchange: a request out, an answer in, over a Link.
#include "http/answer.hpp"
#include "http/link.hpp"
#include "http/request.hpp"

#include <algorithm>
#include <cstring>
#include <utility>

namespace nue::legacy::host_sockets {
namespace {
using namespace http;
constexpr size_t kMostWaiting = 1 << 20, kPiece = 16384, kMostSent = 65536;

class Exchange final : public HttpExchange {
public:
    Exchange(HttpRequest request, Reach reach) : request_(std::move(request)), answer_(request_.method == "HEAD") {
        if (!write_head(request_, head_)) { fail(Error::Invalid); return; }
        const Url& u = request_.url;
        const uint16_t usual = default_port(u.scheme);
        const auto limit = std::chrono::milliseconds(request_.connect_timeout_ms);
        link_.start({u.host, u.port ? u.port : usual, usual == 443, request_.tls}, reach, limit.count() ? Clock::now() + limit : Time::max());
    }
    State pump(uint32_t milliseconds) override {
        const Time until = Clock::now() + std::chrono::milliseconds(milliseconds);
        while (state_ < State::Done) {
            bool moved = false;
            while (state_ < State::Done && step()) moved = true;
            if (moved || full()) break;
            const Time now = Clock::now(), silent = quiet_until();
            if (now >= silent) { fail(Error::TimedOut); break; }
            if (now >= until) break;
            link_.wait(state_ == State::Sending, std::min(until, silent));
        }
        return state_;
    }
    Error error() const override { return error_; }
    int status() const override { return answer_.has_head() ? answer_.status : 0; }
    const std::string& status_line() const override { return answer_.has_head() ? answer_.status_line : kNoText; }
    const HttpHeaders& headers() const override { return answer_.has_head() ? answer_.headers : kNoHeaders; }
    int64_t length() const override { return answer_.has_head() ? answer_.length : -1; }
    uint32_t verify_result() const override { return link_.verify_result(); }
    size_t read(std::span<uint8_t> to) override {
        const size_t n = std::min(to.size(), body_.size() - read_);
        if (n) std::memcpy(to.data(), body_.data() + read_, n);
        read_ += n;
        if (read_ == body_.size()) { body_.clear(); read_ = 0; }
        return n;
    }

private:
    bool full() const { return body_.size() - read_ >= kMostWaiting; }
    // When the silence of the other side has lasted too long. While the caller lets the body lie, nobody asks the other side.
    Time quiet_until() const {
        if (state_ < State::Sending || !request_.answer_timeout_ms) return Time::max();
        return moved_ + std::chrono::milliseconds(request_.answer_timeout_ms);
    }
    void fail(Error e) { state_ = State::Failed; error_ = e; link_.close(); }

    bool step() {
        if (state_ < State::Sending) return step_link();
        const bool moved = state_ == State::Sending ? send() : receive();
        if (moved) moved_ = Clock::now();
        return moved;
    }
    bool step_link() {
        const bool moved = link_.step();
        switch (link_.state()) {
        case Link::State::Failed: fail(link_.error()); return true;
        case Link::State::Open: state_ = State::Sending; moved_ = Clock::now(); return true;
        case Link::State::Resolving: break;
        default: state_ = State::Connecting; break;
        }
        return moved;
    }
    State after_sending() const { return answer_.has_head() ? State::Body : State::Waiting; }
    bool send() {
        const bool in_head = sent_ < head_.size();
        const std::span<const uint8_t> head(reinterpret_cast<const uint8_t*>(head_.data()), head_.size());
        const std::span<const uint8_t> rest = in_head ? head.subspan(sent_) : std::span<const uint8_t>(request_.body).subspan(sent_ - head_.size());
        size_t n = 0;                                       // Windows would take a body of any size at once, and keep a copy of it
        const Error e = link_.send(rest.first(std::min(rest.size(), kMostSent)), n);
        if (e == Error::None && n) {
            sent_ += n;
            if (sent_ == head_.size() + request_.body.size()) state_ = after_sending();
            return true;
        }
        if (e != Error::None && e != Error::WouldBlock) {   // a server that has heard enough answers and hangs up: the answer may be there
            send_error_ = e;
            state_ = after_sending();
            return true;
        }
        return receive();                                   // or it answers and goes on listening
    }
    bool receive() {
        if (full()) { moved_ = Clock::now(); return false; }
        uint8_t piece[kPiece];
        size_t n = 0;
        const Error e = link_.receive(piece, n);
        if (e == Error::WouldBlock) return false;
        if (e != Error::None || !n) {
            if (e == Error::None && answer_.ended()) finish();
            else fail(send_error_ != Error::None ? send_error_ : e != Error::None ? e : Error::ConnectionAborted);
            return true;
        }
        if (read_) { body_.erase(body_.begin(), body_.begin() + ptrdiff_t(read_)); read_ = 0; }
        if (!answer_.feed({piece, n}, body_)) fail(Error::Protocol);
        else if (answer_.complete()) finish();
        else if (answer_.has_head() && (state_ != State::Sending || answer_.status >= 300)) state_ = State::Body;       // whoever refuses wants no more of the request; a 200 does
        return true;
    }
    void finish() { state_ = State::Done; link_.close(); }

    static inline const std::string kNoText{};
    static inline const HttpHeaders kNoHeaders{};
    HttpRequest request_;
    std::string head_;
    Link link_;
    State state_ = State::Resolving;
    Error error_ = Error::None, send_error_ = Error::None;
    size_t sent_ = 0;                                       // of the head and the body
    Time moved_{};
    Answer answer_;
    std::vector<uint8_t> body_;                             // what arrived; read() is at read_
    size_t read_ = 0;
};
}  // namespace

std::unique_ptr<HttpExchange> HttpExchange::start(HttpRequest request, Reach reach) { return std::make_unique<Exchange>(std::move(request), reach); }

}  // namespace nue::legacy::host_sockets
