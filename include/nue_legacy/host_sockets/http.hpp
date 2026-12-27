// One HTTP/1.1 exchange over these sockets, driven by whoever calls pump(): what cellHttp and nlibcurl have in common below their own functions.
#pragma once
#include "nue_legacy/host_sockets/tls.hpp"

#include <memory>
#include <utility>

namespace nue::legacy::host_sockets {

struct Url { std::string scheme, user, password, host, path = "/", query, fragment; uint16_t port = 0; /* 0 in the text: the scheme's own */ };
bool parse(std::string_view text, Url& out);

using HttpHeaders = std::vector<std::pair<std::string, std::string>>;
struct HttpRequest { std::string method = "GET"; Url url; HttpHeaders headers; std::vector<uint8_t> body; TlsOptions tls; uint32_t connect_timeout_ms = 30000, answer_timeout_ms = 30000; };
class HttpExchange {
public:
    enum class State : uint32_t { Resolving, Connecting, Sending, Waiting /* for the answer's head */, Body, Done, Failed };
    static std::unique_ptr<HttpExchange> start(HttpRequest request, Reach reach);
    virtual ~HttpExchange() = default;
    virtual State pump(uint32_t milliseconds = 0) = 0;               // does what can be done now, waiting for the socket at most that long
    virtual Error error() const = 0;                                 // of a failed one
    virtual int status() const = 0;                                  // from State::Body on: 200, 404 ...
    virtual const HttpHeaders& headers() const = 0;
    virtual int64_t length() const = 0;                              // of the body; -1: not said
    virtual size_t read(std::span<uint8_t> to) = 0;                  // body bytes that have arrived, chunks already joined
};

}  // namespace nue::legacy::host_sockets
