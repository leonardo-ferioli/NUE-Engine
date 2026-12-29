// What a server may send, cut at every byte, without a socket.
#include "http/answer.hpp"
#include "nue_test.h"

using namespace nue::legacy::host_sockets;
using http::Answer;

struct Read { bool right = false, complete = false; int status = 0; std::string line, headers, body; int64_t length = 0; };
// `cuts`: how many bytes at a time, or, negative, one cut after that many.
static Read read(const std::string& text, int cuts, bool only_head = false, bool closed = false) {
    Answer a(only_head);
    std::vector<uint8_t> body;
    const auto* data = reinterpret_cast<const uint8_t*>(text.data());
    Read r;
    r.right = true;
    for (size_t at = 0; at < text.size() && r.right;) {
        const size_t left = text.size() - at, n = cuts > 0 ? std::min(size_t(cuts), left) : at ? left : std::min(size_t(-cuts), left);
        r.right = a.feed({data + at, n}, body);
        at += n;
    }
    if (closed && r.right) r.right = a.ended();
    r.complete = a.complete();
    if (!a.has_head()) return r;
    r.status = a.status;
    r.line = a.status_line;
    r.length = a.length;
    for (const auto& [name, value] : a.headers) r.headers += name + "=" + value + "|";
    r.body.assign(body.begin(), body.end());
    return r;
}

struct Case { const char* what; std::string text; bool only_head, closed; int status; const char* headers; const char* body; int64_t length; };
static const Case kGood[] = {
    {"length", "HTTP/1.1 200 OK\r\nContent-Length: 5\r\nX-A:  b c \t\r\nEmpty:\r\n\r\nhello", false, false, 200, "Content-Length=5|X-A=b c|Empty=|", "hello", 5},
    {"no reason, bare line ends", "HTTP/1.0 404\nContent-Length: 2\n\nno", false, false, 404, "Content-Length=2|", "no", 2},
    {"chunks", "HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n5\r\nhello\r\nB;x=\"y\"\r\n, wonderful\r\n001 \r\n!\r\n0\r\nTrailer: x\r\n\r\n", false, false, 200, "Transfer-Encoding=chunked|", nullptr, -1},
    {"chunks win over a length", "HTTP/1.1 200 OK\r\nContent-Length: 99\r\nTransfer-Encoding: gzip, Chunked\r\n\r\n2\r\nhi\r\n0\r\n\r\n", false, false, 200, "Content-Length=99|Transfer-Encoding=gzip, Chunked|", "hi", -1},
    {"until the end", "HTTP/1.1 200 Fine by me\r\nServer: x\r\n\r\nall that comes\r\n\r\n", false, true, 200, "Server=x|", "all that comes\r\n\r\n", -1},
    {"an empty body until the end", "HTTP/1.1 200 OK\r\n\r\n", false, true, 200, "", "", -1},
    {"length 0", "HTTP/1.1 200 OK\r\nContent-Length: 0\r\n\r\n", false, false, 200, "Content-Length=0|", "", 0},
    {"no content", "HTTP/1.1 204 No Content\r\n\r\n", false, false, 204, "", "", 0},
    {"not modified", "HTTP/1.1 304 Not Modified\r\nContent-Length: 10\r\n\r\n", false, false, 304, "Content-Length=10|", "", 10},
    {"only the head", "HTTP/1.1 200 OK\r\nContent-Length: 1000\r\n\r\n", true, false, 200, "Content-Length=1000|", "", 1000},
    {"continue first", "HTTP/1.1 100 Continue\r\nX: 1\r\n\r\nHTTP/1.1 103 Early Hints\r\n\r\nHTTP/1.1 201 Created\r\nContent-Length: 2\r\n\r\nok", false, false, 201, "Content-Length=2|", "ok", 2},
    {"a value over lines", "HTTP/1.1 200 OK\r\nX-Long: one\r\n  two\r\n\tthree\r\nX-None:\r\n later\r\nContent-Length: 1\r\n\r\n.", false, false, 200, "X-Long=one two three|X-None=later|Content-Length=1|", ".", 1},
    {"twice the same header", "HTTP/1.1 200 OK\r\nSet-Cookie: a\r\nSet-Cookie: b\r\nContent-Length: 1, 1\r\ncontent-length: 1\r\n\r\nx", false, false, 200, "Set-Cookie=a|Set-Cookie=b|Content-Length=1, 1|content-length=1|", "x", 1},
    {"an empty line first", "\r\nHTTP/1.1 200 OK\r\nContent-Length: 1\r\n\r\nx", false, false, 200, "Content-Length=1|", "x", 1},
    {"more than was said", "HTTP/1.1 200 OK\r\nContent-Length: 1\r\n\r\nxyz", false, false, 200, "Content-Length=1|", "x", 1},
};

TEST_CASE(cut_everywhere) {
    for (const Case& c : kGood) {
        const char* const body = c.body ? c.body : "hello, wonderful!";
        for (int cuts = -int(c.text.size()); cuts <= 7; ++cuts) {
            if (!cuts) continue;
            const Read r = read(c.text, cuts, c.only_head, c.closed);
            if (r.right && r.complete && r.status == c.status && r.headers == c.headers && r.body == body && r.length == c.length) { ++nue_test::checks(); continue; }
            CHECK(false);
            std::printf("  %s, cut %d: right %d complete %d status %d length %lld headers \"%s\" body \"%s\"\n", c.what, cuts, r.right, r.complete, r.status, (long long)r.length, r.headers.c_str(), r.body.c_str());
        }
    }
    CHECK_STR(read(kGood[4].text, 3).line.c_str(), "HTTP/1.1 200 Fine by me");
}

TEST_CASE(ends_too_early) {
    for (const Case& c : kGood) {
        if (c.closed || std::strcmp(c.what, "more than was said") == 0) continue;            // those have no place where they are too short
        for (size_t n = 0; n < c.text.size(); ++n) {
            Read r = read(c.text.substr(0, n), 1000, c.only_head);
            CHECK(r.right && !r.complete);
            r = read(c.text.substr(0, n), 1000, c.only_head, true);
            const bool last_chunk = c.text.substr(0, n).find("\r\n0\r\n") != std::string::npos;       // the body is whole then
            CHECK(r.right == last_chunk);
        }
    }
}

TEST_CASE(not_http) {
    const std::string head = "HTTP/1.1 200 OK\r\n", chunked = head + "Transfer-Encoding: chunked\r\n\r\n";
    const std::string bad[] = {
        "SSH-2.0-OpenSSH\r\n", "<html>\r\n", "HTTP/1.1\r\n", "HTTP/x 200 OK\r\n", "HTTP/1.1 20\r\n", "HTTP/1.1 2000 OK\r\n", "HTTP/1.1 abc OK\r\n", "HTTP/1.1 099 x\r\n", "HTTP/1.1 101 Switching Protocols\r\n\r\n",
        head + "no colon\r\n", head + ": no name\r\n", head + "a name: x\r\n", head + " goes on with nothing\r\n",
        head + "Content-Length: x\r\n\r\n", head + "Content-Length: -1\r\n\r\n", head + "Content-Length: \r\n\r\n", head + "Content-Length: 1, 2\r\n\r\n", head + "Content-Length: 1\r\nContent-Length: 2\r\n\r\n",
        head + "Content-Length: 99999999999999999999\r\n\r\n", chunked + "x\r\n", chunked + "\r\n", chunked + "-1\r\n", chunked + "fffffffffffffffff\r\n", chunked + "2\r\nabc\r\n"};
    for (const std::string& t : bad) for (const int cuts : {1, 1000}) {
        const Read r = read(t, cuts);
        CHECK(!r.right);
        if (r.right) std::printf("  taken: %s\n", t.c_str());
    }
}

TEST_CASE(no_end) {
    const auto taken = [](const std::string& start, const std::string& again) {              // how many bytes until it has enough; 0: never
        Answer a;
        std::vector<uint8_t> body;
        const auto feed = [&](const std::string& s) { return a.feed({reinterpret_cast<const uint8_t*>(s.data()), s.size()}, body); };
        if (!feed(start)) return size_t(1);
        for (size_t n = 0; n < 1000000; n += again.size()) if (!feed(again)) return n + 1;
        return size_t(0);
    };
    const std::string chunked = "HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n";
    const struct { std::string start, again; } endless[] = {
        {"HTTP/1.1 200 ", "x"}, {"HTTP/1.1 200 OK\r\n", "X: y\r\n"}, {"HTTP/1.1 200 OK\r\nX: ", "xxxx"}, {"", "\r\n"}, {"", "HTTP/1.1 100 Continue\r\n\r\n"}, {chunked, "0"}, {chunked + "1;", "x"}, {chunked + "0\r\n", "X: y\r\n"}};
    for (const auto& e : endless) {
        const size_t n = taken(e.start, e.again);
        CHECK(n > 60000 && n < 70000);
        if (!(n > 60000 && n < 70000)) std::printf("  \"%s\" after \"%s\": %zu\n", e.again.c_str(), e.start.c_str(), n);
    }
    CHECK_EQ(taken(chunked, "1\r\nx\r\n"), size_t(0));      // many chunks are a long body, and no endless line
    CHECK_EQ(taken("HTTP/1.1 200 OK\r\n\r\n", "body"), size_t(0));
}

TEST_CASE(headers) {
    const HttpHeaders h = {{"Content-Type", "a"}, {"x", "b"}, {"X", "c"}};
    CHECK(find_header(h, "content-TYPE") == &h[0].second && find_header(h, "X") == &h[1].second && !find_header(h, "Content") && !find_header({}, "x"));
}

TEST_MAIN_BEGIN
    RUN(cut_everywhere);
    RUN(ends_too_early);
    RUN(not_http);
    RUN(no_end);
    RUN(headers);
TEST_MAIN_END
