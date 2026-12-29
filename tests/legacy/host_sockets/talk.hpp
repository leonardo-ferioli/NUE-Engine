// One HttpExchange and the server it talks to, in one thread: the test says what the server hears and says, and when.
#pragma once
#include "loopback.hpp"
#include "nue_legacy/host_sockets/http.hpp"

#include <memory>
#include <utility>

namespace loopback {

using State = HttpExchange::State;

struct Talk {
    Address at, from;
    Socket listener, side;                                  // `side`: the server's end of the connection
    std::unique_ptr<HttpExchange> x;
    std::string body;                                       // what the exchange gave to read()

    explicit Talk(HttpRequest request = {}, std::string_view rest = "/", std::string_view scheme = "http") : listener(listening(at)) {
        CHECK(parse(std::string(scheme) + "://127.0.0.1:" + std::to_string(at.port) + std::string(rest), request.url));
        x = HttpExchange::start(std::move(request), Reach::Machine);
    }
    State pump(uint32_t milliseconds = 0) {
        const State s = x->pump(milliseconds);
        uint8_t room[5000];
        while (const size_t n = x->read(room)) body.append(reinterpret_cast<const char*>(room), n);
        return s;
    }
    void answer_the_door() {
        for (const Watch w; !side.is_open() && w() < kLong;) {
            pump(1);
            const Error e = listener.accept(side, from);
            CHECK(e == Error::None || e == Error::WouldBlock);
            if (e != Error::None && e != Error::WouldBlock) return;
        }
        CHECK(side.is_open());
    }
    // The request until its head ends, and `more` bytes after that; `heard`: what came of it before.
    std::string hear(size_t more = 0, std::string heard = {}) {
        if (!side.is_open()) answer_the_door();
        for (const Watch w; w() < 3 * kLong;) {
            const size_t end = heard.find("\r\n\r\n");
            if (end != heard.npos && heard.size() >= end + 4 + more) return heard;
            pump();
            uint8_t room[8192];
            size_t n = 0;
            const Error e = side.receive(room, 0, n);
            if (e == Error::WouldBlock) { ready(side, kRead, 1); continue; }
            if (e != Error::None || !n) break;
            heard.append(reinterpret_cast<const char*>(room), n);
        }
        CHECK(false);
        return heard;
    }
    // Everything of `text`, while the exchange takes it. How much went out before the exchange was over.
    size_t say(std::string_view text) {
        size_t said = 0;
        for (const Watch w; said < text.size() && w() < kLong;) {
            size_t n = 0;
            const Error e = side.send(bytes(text.substr(said)), 0, n);
            said += n;
            if (e == Error::WouldBlock) { if (pump(1) >= State::Done) break; }
            else if (e != Error::None) break;
        }
        return said;
    }
    State finish() {
        State s = pump();
        for (const Watch w; s < State::Done && w() < kLong;) s = pump(20);
        return s;
    }
};

}  // namespace loopback
