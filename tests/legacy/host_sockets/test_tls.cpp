// The place of the TLS provider: what an exchange asks of it, with one that only turns bits around, and what happens without any.
#include "talk.hpp"

using namespace loopback;

namespace {
constexpr uint8_t kKey = 0x5A;
std::string turned(std::string_view s) { std::string t(s); for (char& c : t) c = char(uint8_t(c) ^ kKey); return t; }

// "hi" one way, two bytes back: "ok", or "no".
class Session final : public TlsSession {
public:
    Session(Socket& s, int& alive) : s_(s), alive_(alive) { ++alive_; }
    ~Session() override { --alive_; }
    Error handshake() override {
        size_t n = 0;
        while (said_ < 2) {
            const Error e = s_.send(bytes(std::string_view("hi").substr(said_)), 0, n);
            if (e != Error::None) return e == Error::WouldBlock ? Error::InProgress : e;
            said_ += n;
        }
        while (heard_ < 2) {
            const Error e = s_.receive({answer_ + heard_, 2 - heard_}, 0, n);
            if (e != Error::None) return e == Error::WouldBlock ? Error::InProgress : e;
            if (!n) return Error::TlsFailed;
            heard_ += n;
        }
        return answer_[0] == 'o' ? Error::None : Error::TlsFailed;
    }
    Error send(std::span<const uint8_t> data, size_t& sent) override {
        const std::string t = turned({reinterpret_cast<const char*>(data.data()), std::min<size_t>(data.size(), 1000)});
        return s_.send(bytes(t), 0, sent);
    }
    // Takes more from the socket than it is asked for, as real ones do: what it holds back is not to be seen with poll().
    Error receive(std::span<uint8_t> data, size_t& received) override {
        received = 0;
        if (held_.empty()) {
            uint8_t room[4096];
            size_t n = 0;
            const Error e = s_.receive(room, 0, n);
            if (e != Error::None || !n) return e;
            held_ = turned({reinterpret_cast<const char*>(room), n});
        }
        received = std::min<size_t>({data.size(), held_.size(), 7});
        std::memcpy(data.data(), held_.data(), received);
        held_.erase(0, received);
        return Error::None;
    }
    uint32_t verify_result() const override { return heard_ == 2 && answer_[0] != 'o' ? 1 : 0; }
    void close() override {}
private:
    Socket& s_;
    int& alive_;
    size_t said_ = 0, heard_ = 0;
    uint8_t answer_[2] = {};
    std::string held_;
};
class Provider final : public TlsProvider {
public:
    std::unique_ptr<TlsSession> connect(Socket& s, const TlsOptions& options) override {
        asked = options;
        if (!willing) return nullptr;
        return std::make_unique<Session>(s, alive);
    }
    TlsOptions asked;
    bool willing = true;
    int alive = 0;
};

HttpRequest with(std::string server_name, bool verify, uint32_t connect_timeout_ms = 30000) {
    HttpRequest r;
    r.tls.server_name = std::move(server_name);
    r.tls.verify = verify;
    r.tls.authorities = {{1, 2, 3}};
    r.connect_timeout_ms = connect_timeout_ms;
    return r;
}
}  // namespace

TEST_CASE(without) {
    CHECK(tls_provider() == nullptr);
    for (int i = 0; i < 2; ++i) {                           // the second time without a line in the log
        Talk t({}, "/", "https");
        CHECK(t.finish() == State::Failed && t.x->error() == Error::TlsFailed && t.x->status() == 0);
    }
}

TEST_CASE(through_it) {
    Provider p;
    set_tls_provider(&p);
    {
        Talk t(with("", true), "/secret", "https");
        t.answer_the_door();
        t.pump(20);
        CHECK(t.pump() == State::Connecting);               // nothing of the request before the two agree
        CHECK_STR(read(t.side, 2).c_str(), "hi");
        CHECK(p.asked.server_name == "127.0.0.1" && p.asked.verify && p.asked.authorities.size() == 1);
        t.say("o");
        t.pump(20);
        CHECK(t.pump() == State::Connecting);
        t.say("k");
        for (const Watch w; t.pump(5) < State::Waiting && w() < kLong;) {}
        const std::string start = "GET /secret HTTP/1.1\r\n";
        CHECK(turned(read(t.side, start.size())) == start);
        std::string body(50000, 'b');
        for (size_t i = 0; i < body.size(); ++i) body[i] = char(i * 3);
        t.say(turned("HTTP/1.1 200 OK\r\nContent-Length: 50000\r\n\r\n" + body));
        CHECK(t.finish() == State::Done && t.x->status() == 200 && t.body == body && t.x->verify_result() == 0);
        CHECK_EQ(p.alive, 0);                               // the session goes with the connection, before the socket
    }
    {
        Talk t(with("nue.example", false), "/", "https");
        t.answer_the_door();
        for (const Watch w; !ready(t.side, kRead, 1) && w() < kLong;) t.pump(5);
        CHECK(p.asked.server_name == "nue.example" && !p.asked.verify);
        t.say("no");
        CHECK(t.finish() == State::Failed && t.x->error() == Error::TlsFailed && t.x->verify_result() == 1);
        CHECK_EQ(p.alive, 0);
    }
    {
        const Watch watch;
        Talk t(with("", true, 200), "/", "https");          // a handshake that never ends is a connection that never comes
        CHECK(t.finish() == State::Failed && t.x->error() == Error::TimedOut);
        CHECK(watch() >= 199 && watch() < 5000);
        CHECK_EQ(p.alive, 0);
    }
    {
        Talk t(with("", true), "/", "https");
        t.answer_the_door();
        for (const Watch w; !ready(t.side, kRead, 1) && w() < kLong;) t.pump(5);
        CHECK_EQ(p.alive, 1);
        t.x.reset();
        CHECK_EQ(p.alive, 0);
    }
    p.willing = false;
    Talk t({}, "/", "https");
    CHECK(t.finish() == State::Failed && t.x->error() == Error::TlsFailed);
    set_tls_provider(nullptr);
    CHECK(tls_provider() == nullptr);
}

TEST_MAIN_BEGIN
    if (!loopback::there()) return 77;
    RUN(without);
    RUN(through_it);
TEST_MAIN_END
