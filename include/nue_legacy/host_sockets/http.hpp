// One HTTP/1.1 exchange over these sockets, driven by whoever calls pump(): what cellHttp and nlibcurl have in common below their own functions.
//
//   auto x = HttpExchange::start({.url = url}, reach);
//   while (x->pump(10) < HttpExchange::State::Done) while (size_t n = x->read(room)) use(room, n);
//   while (size_t n = x->read(room)) use(room, n);                                    // Done says that everything arrived, not that it was read
//
// One connection per exchange. Redirections and refusals (401) are answers like others: the caller starts the next exchange, with resolve() for a Location.
#pragma once
#include "nue_legacy/host_sockets/tls.hpp"

#include <memory>
#include <utility>

namespace nue::legacy::host_sockets {

struct Url { std::string scheme, user, password, host, path = "/", query, fragment; uint16_t port = 0; /* 0 in the text: the scheme's own */ };
bool parse(std::string_view text, Url& out);        // with a scheme and a host. Escapes (%20) stay; `port` is 0 when the text names none
std::string text(const Url& url);
uint16_t default_port(std::string_view scheme);     // 80, 443; 0: no idea
bool resolve(const Url& base, std::string_view reference, Url& out);       // "../b?c", "//host/x" or a whole URL, as it stands in an answer from `base`

using HttpHeaders = std::vector<std::pair<std::string, std::string>>;
const std::string* find_header(const HttpHeaders& headers, std::string_view name);      // the first of that name, in capitals or not; null: none

// Host, Content-Length, Connection and Transfer-Encoding are the exchange's own: the last three are dropped from `headers`, a Host there is taken. The user of the URL
// becomes an Authorization (Basic) when `headers` has none. tls.server_name: empty means the URL's host. Time limits in milliseconds, 0: none.
struct HttpRequest { std::string method = "GET"; Url url; HttpHeaders headers; std::vector<uint8_t> body; TlsOptions tls; uint32_t connect_timeout_ms = 30000, answer_timeout_ms = 30000; };
class HttpExchange {
public:
    enum class State : uint32_t { Resolving, Connecting, Sending, Waiting /* for the answer's head */, Body, Done, Failed };
    static std::unique_ptr<HttpExchange> start(HttpRequest request, Reach reach);
    virtual ~HttpExchange() = default;
    // Does what can be done now, waiting for the socket at most that long; returns as soon as something moved. It takes no more from the server while 1 MiB waits for read().
    // connect_timeout_ms is for everything up to the connection, TLS included; answer_timeout_ms runs while nothing moves after that.
    virtual State pump(uint32_t milliseconds = 0) = 0;
    // Of a failed one: Invalid (the request itself), what the resolver or the socket said, TimedOut, TlsFailed, ConnectionAborted (the server closed before the end of its
    // answer), Protocol (what it sent is not HTTP, or its head has no end)
    virtual Error error() const = 0;
    virtual int status() const = 0;                                  // 200, 404 ... once the head is there, at the latest from State::Body on; 0 before
    virtual const std::string& status_line() const = 0;              // "HTTP/1.1 200 OK"
    virtual const HttpHeaders& headers() const = 0;
    virtual int64_t length() const = 0;                              // of the body; -1: not said
    virtual size_t read(std::span<uint8_t> to) = 0;                  // body bytes that have arrived, chunks already joined. Also of a failed one: what came until then
    virtual uint32_t verify_result() const = 0;                      // of the TLS session (TlsSession::verify_result)
};

}  // namespace nue::legacy::host_sockets
