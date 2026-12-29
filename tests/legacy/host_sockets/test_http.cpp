// Whole exchanges with a server in the test: requests, every kind of answer in pieces, and every way in which it can go wrong.
#include "talk.hpp"

using namespace loopback;

static HttpRequest request(std::string method, HttpHeaders headers = {}, std::string_view body = {}) {
    HttpRequest r;
    r.method = std::move(method);
    r.headers = std::move(headers);
    r.body.assign(body.begin(), body.end());
    return r;
}
static bool failed(Talk& t, Error e) {
    const State s = t.finish();
    if (s == State::Failed && t.x->error() == e) return true;
    std::printf("  state %u, error %s\n", unsigned(s), name(t.x->error()));
    return false;
}

TEST_CASE(what_is_asked) {
    Talk t(request("GET", {{"X-Test", "1"}, {"Content-Length", "77"}, {"connection", "keep-alive"}, {"Accept", "*/*"}}), "/a%20b/c?d=e&f#g");
    CHECK(t.hear() == "GET /a%20b/c?d=e&f HTTP/1.1\r\nHost: 127.0.0.1:" + std::to_string(t.at.port) + "\r\nX-Test: 1\r\nAccept: */*\r\nConnection: close\r\n\r\n");
    CHECK(t.x->status() == 0 && t.x->headers().empty() && t.x->length() == -1 && t.x->status_line().empty());
    t.say("HTTP/1.1 200 All right\r\nContent-Length: 2\r\nX-Answer: yes\r\n\r\nok");
    CHECK(t.finish() == State::Done && t.x->error() == Error::None);
    CHECK(t.x->status() == 200 && t.x->length() == 2 && t.body == "ok" && t.x->status_line() == "HTTP/1.1 200 All right" && t.x->verify_result() == 0);
    const std::string* h = find_header(t.x->headers(), "x-answer");
    CHECK(h && *h == "yes");
    CHECK(t.x->pump(1000) == State::Done);                  // and stays so, at once

    Talk named(request("GET", {{"Host", "nue.example"}}));
    CHECK(named.hear() == "GET / HTTP/1.1\r\nHost: nue.example\r\nConnection: close\r\n\r\n");
    Talk nothing(request("POST"));
    CHECK(nothing.hear().find("\r\nContent-Length: 0\r\n") != std::string::npos);
    HttpRequest r = request("OPTIONS");
    Talk known(std::move(r), "/");
    CHECK(known.hear().substr(0, 20) == "OPTIONS / HTTP/1.1\r\n");
}

TEST_CASE(who_asks) {
    HttpRequest r;
    Address at;
    Socket listener = listening(at);
    CHECK(parse("http://me%40home:open%3Asesame@localhost:" + std::to_string(at.port) + "/", r.url));
    for (const bool own : {false, true}) {
        r.headers.clear();
        if (own) r.headers.push_back({"Authorization", "Mine"});
        auto x = HttpExchange::start(r, Reach::Machine);
        Socket side;
        Address from;
        for (const Watch w; !side.is_open() && w() < kLong;) { x->pump(1); listener.accept(side, from); }
        for (const Watch w; x->pump(1) < State::Waiting && w() < kLong;) {}
        std::string heard;
        while (!heard.ends_with("\r\n\r\n")) { const std::string byte = read(side, 1); if (byte.empty()) break; heard += byte; }
        CHECK(heard.find(own ? "\r\nAuthorization: Mine\r\n" : "\r\nAuthorization: Basic bWVAaG9tZTpvcGVuOnNlc2FtZQ==\r\n") != std::string::npos);
        CHECK(heard.find("\r\nHost: localhost:" + std::to_string(at.port) + "\r\n") != std::string::npos);
    }
}

TEST_CASE(a_long_body) {
    std::string much;
    for (size_t i = 0; much.size() < 3000000; ++i) much += char(i * 11 + (i >> 10));
    Talk t(request("PUT", {}, much));
    const std::string heard = t.hear(much.size());
    const size_t start = heard.find("\r\n\r\n") + 4;
    CHECK(heard.find("\r\nContent-Length: 3000000\r\n") < start && heard.compare(start, std::string::npos, much) == 0);
    t.say("HTTP/1.1 201 Created\r\nContent-Length: 0\r\n\r\n");
    CHECK(t.finish() == State::Done && t.x->status() == 201 && t.body.empty());
}

// Each kind of body with the answer cut at every byte: first a part, which the exchange takes, then the rest.
TEST_CASE(cut_everywhere) {
    const struct { const char* text; bool close; const char* method; int status; const char* body; } all[] = {
        {"HTTP/1.1 200 OK\r\nContent-Length: 10\r\n\r\n0123456789", false, "GET", 200, "0123456789"},
        {"HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n4\r\n0123\r\n6;x\r\n456789\r\n0\r\nT: x\r\n\r\n", false, "GET", 200, "0123456789"},
        {"HTTP/1.0 200 OK\r\nX: a\r\n b\r\n\r\n0123456789", true, "GET", 200, "0123456789"},
        {"HTTP/1.1 100 Continue\r\n\r\nHTTP/1.1 200 OK\r\nContent-Length: 2\r\n\r\nok", false, "POST", 200, "ok"},
        {"HTTP/1.1 204 No Content\r\n\r\n", false, "DELETE", 204, ""},
        {"HTTP/1.1 200 OK\r\nContent-Length: 10\r\n\r\n", false, "HEAD", 200, ""}};
    for (const auto& c : all) {
        const std::string_view text = c.text;
        for (size_t cut = 0; cut <= text.size(); ++cut) {
            Talk t(request(c.method));
            t.hear();
            CHECK_EQ(t.say(text.substr(0, cut)), cut);
            t.pump(5);
            CHECK_EQ(t.say(text.substr(cut)), text.size() - cut);
            if (c.close) t.side.close();
            const State s = t.finish();
            if (s == State::Done && t.x->status() == c.status && t.body == c.body) { ++nue_test::checks(); continue; }
            CHECK(false);
            std::printf("  %s cut at %zu: state %u error %s status %d body \"%s\"\n", c.method, cut, unsigned(s), name(t.x->error()), t.x->status(), t.body.c_str());
        }
    }
}

TEST_CASE(closed_too_early) {
    for (const char* said : {"", "HTTP/1.1 200", "HTTP/1.1 200 OK\r\nContent-Length: 10\r\n", "HTTP/1.1 100 Continue\r\n\r\n"}) {
        Talk t;
        t.hear();
        t.say(said);
        t.side.close();
        CHECK(failed(t, Error::ConnectionAborted) && t.x->status() == 0);
    }
    Talk t;
    t.hear();
    t.say("HTTP/1.1 200 OK\r\nContent-Length: 10\r\n\r\n01234");
    t.side.close();
    CHECK(failed(t, Error::ConnectionAborted));
    CHECK(t.x->status() == 200 && t.x->length() == 10 && t.body == "01234");                  // what came is there
    Talk chunks;
    chunks.hear();
    chunks.say("HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n5\r\n01234\r\n");
    chunks.side.close();
    CHECK(failed(chunks, Error::ConnectionAborted) && chunks.body == "01234");
    Talk reset;                                             // a body without a length ends with the connection, but not with one that broke
    reset.hear();
    reset.say("HTTP/1.1 200 OK\r\n\r\n01234");
    while (reset.body.size() < 5 && reset.pump(20) < State::Done) {}
    reset.side.set(Option::Linger, 0);
    reset.side.close();
    CHECK(failed(reset, Error::ConnectionReset) && reset.body == "01234");
}

TEST_CASE(not_http) {
    Talk t;
    t.hear();
    t.say("SSH-2.0-nue\r\n");
    CHECK(failed(t, Error::Protocol));
    Talk endless;
    endless.hear();
    std::string line = "HTTP/1.1 200 OK\r\n";
    size_t said = 0;
    for (const Watch w; endless.x->pump() < State::Done && w() < kLong; line = "X-Never: ends\r\n") said += endless.say(line);
    CHECK(failed(endless, Error::Protocol) && said > 60000);
}

TEST_CASE(answered_early) {                                 // "that is too much", while the body is still on its way
    Talk t(request("POST", {}, std::string(30000000, 'x')));
    t.hear();
    CHECK(t.pump() == State::Sending);
    t.say("HTTP/1.1 413 Payload Too Large\r\nContent-Length: 4\r\n\r\nstop");
    CHECK(t.finish() == State::Done && t.x->status() == 413 && t.body == "stop");
}

TEST_CASE(answered_while_sending) {                         // the server is content, begins to answer and goes on listening
    const std::string much(12000000, 'x');
    Talk t(request("POST", {}, much));
    std::string heard = t.hear();
    t.say("HTTP/1.1 200 OK\r\nContent-Length: 4\r\n\r\nab");
    for (const Watch w; t.body != "ab" && w() < kLong;) t.pump(5);
    CHECK(t.body == "ab" && t.pump() == State::Sending && t.x->status() == 200);
    heard = t.hear(much.size(), std::move(heard));
    CHECK(heard.compare(heard.find("\r\n\r\n") + 4, std::string::npos, much) == 0);
    t.say("cd");
    CHECK(t.finish() == State::Done && t.body == "abcd");
}

TEST_CASE(nobody_reads) {                                   // a long answer waits at the server, not in memory
    Talk t;
    t.hear();
    std::string much(4000000, 'y');
    for (size_t i = 0; i < much.size(); ++i) much[i] = char(i * 13 + (i >> 9));
    const std::string whole = "HTTP/1.1 200 OK\r\nContent-Length: 4000000\r\n\r\n" + much;
    size_t said = 0;
    std::string body;
    std::vector<uint8_t> room(much.size());
    HttpExchange& x = *t.x;
    size_t most = 0;
    for (const Watch w; body.size() < much.size() && w() < 4 * kLong;) {
        for (int i = 0; i < 20; ++i) {
            size_t n = 0;
            if (said < whole.size()) t.side.send(bytes(whole).subspan(said), 0, n);
            said += n;
            x.pump(1);
        }
        const size_t n = x.read(room);
        most = std::max(most, n);
        body.append(reinterpret_cast<const char*>(room.data()), n);
    }
    CHECK(body == much && x.pump() == State::Done);
    CHECK(most > 0 && most <= (1 << 20) + 16384);
}

TEST_CASE(silence) {
    HttpRequest r;
    r.answer_timeout_ms = 150;
    const Watch watch;
    Talk t(r);
    t.hear();
    CHECK(failed(t, Error::TimedOut));
    CHECK(watch() >= 149 && watch() < 5000);
    r.answer_timeout_ms = 800;
    Talk slow(r);                                           // slow is not silent
    slow.hear();
    slow.say("HTTP/1.1 200 OK\r\nContent-Length: 6\r\n\r\n");
    for (int i = 0; i < 6; ++i) {
        for (const Watch w; w() < 200;) slow.pump(10);
        slow.say("z");
    }
    CHECK(slow.finish() == State::Done && slow.body == "zzzzzz");
    Talk never;
    CHECK(never.x->pump(0) < State::Done);
    never.x.reset();                                        // whoever has lost interest lets go of it
}

TEST_CASE(no_way_there) {
    const auto ends = [](const char* url, Reach reach) {
        HttpRequest r;
        CHECK(parse(url, r.url));
        auto x = HttpExchange::start(r, reach);
        for (const Watch w; x->pump(20) < State::Done && w() < kLong;) {}
        return x->pump() == State::Failed ? x->error() : Error::None;
    };
    CHECK(ends(("http://127.0.0.1:" + std::to_string(nobody().port) + "/").c_str(), Reach::Machine) == Error::ConnectionRefused);
    CHECK(ends("http://example.com/", Reach::Machine) == Error::NameNotFound);
    CHECK(ends("http://example.com/", Reach::LocalNetwork) == Error::NameNotFound);
    CHECK(ends("http://8.8.8.8/", Reach::LocalNetwork) == Error::NetworkUnreachable);
    CHECK(ends("http://192.168.1.1/", Reach::Machine) == Error::NetworkUnreachable);
    CHECK(ends("ftp://127.0.0.1/", Reach::Machine) == Error::Invalid);
}

TEST_CASE(second_address) {                                 // "localhost" is 127.0.0.1 and ::1, and this server listens at the second
    if (!there_v6()) return;
    Address at, from;
    Socket listener = listening(at, Reach::Machine, true), side;
    HttpRequest r;
    CHECK(parse("http://localhost:" + std::to_string(at.port) + "/", r.url));
    auto x = HttpExchange::start(r, Reach::Machine);
    for (const Watch w; !side.is_open() && w() < kLong;) { x->pump(1); listener.accept(side, from); }
    CHECK(side.is_open() && text(from) == "::1");
    CHECK(send_all(side, "HTTP/1.1 200 OK\r\nContent-Length: 0\r\n\r\n") == Error::None);
    for (const Watch w; x->pump(20) < State::Done && w() < kLong;) {}
    CHECK(x->pump() == State::Done && x->status() == 200);
}

TEST_CASE(impossible_requests) {
    const auto refused = [](HttpRequest r) {
        if (r.url.host.empty()) parse("http://127.0.0.1:9/", r.url);
        auto x = HttpExchange::start(std::move(r), Reach::Machine);
        return x->pump() == State::Failed && x->error() == Error::Invalid;
    };
    CHECK(refused(request("GE T")) && refused(request("")) && refused(request("GET\r\nX: y")));
    CHECK(refused(request("GET", {{"X", "a\r\nY: b"}})) && refused(request("GET", {{"X Y", "a"}})) && refused(request("GET", {{"", "a"}})) && refused(request("GET", {{"X", "a\nb"}})));
    HttpRequest r;
    r.url.scheme = "http";
    r.url.host = "127.0.0.1";
    r.url.path = "/a b";                                    // not from parse(), which would have refused it
    CHECK(refused(r));
    r.url.path = "/";
    r.url.host = "nue\r\nX: y";
    CHECK(refused(r));
}

TEST_MAIN_BEGIN
    if (!loopback::there()) return 77;
    RUN(what_is_asked);
    RUN(who_asks);
    RUN(a_long_body);
    RUN(cut_everywhere);
    RUN(closed_too_early);
    RUN(not_http);
    RUN(answered_early);
    RUN(answered_while_sending);
    RUN(nobody_reads);
    RUN(silence);
    RUN(no_way_there);
    RUN(second_address);
    RUN(impossible_requests);
TEST_MAIN_END
