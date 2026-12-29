// The request line and the headers, checked.
#include "http/request.hpp"

#include "http/text.hpp"

namespace nue::legacy::host_sockets::http {
namespace {
std::string unescaped(std::string_view s) {                         // %41 is A
    std::string out;
    const auto value = [](char c) { return digit(c) ? c - '0' : lower(c) >= 'a' && lower(c) <= 'f' ? lower(c) - 'a' + 10 : -1; };
    for (size_t i = 0; i < s.size(); ++i) {
        if (s[i] == '%' && i + 2 < s.size() && value(s[i + 1]) >= 0 && value(s[i + 2]) >= 0) {
            out += char(value(s[i + 1]) << 4 | value(s[i + 2]));
            i += 2;
        } else {
            out += s[i];
        }
    }
    return out;
}
std::string base64(std::string_view s) {
    static constexpr char kDigits[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string out;
    for (size_t i = 0; i < s.size(); i += 3) {
        const size_t n = std::min<size_t>(3, s.size() - i);
        uint32_t v = 0;
        for (size_t k = 0; k < 3; ++k) v = v << 8 | (k < n ? uint8_t(s[i + k]) : 0u);
        for (size_t k = 0; k < 4; ++k) out += k <= n ? kDigits[v >> (18 - 6 * k) & 63] : '=';
    }
    return out;
}
void line(std::string& out, std::string_view name, std::string_view value) { ((((out += name) += ": ") += value) += "\r\n"); }
}  // namespace

bool write_head(const HttpRequest& r, std::string& out) {
    const Url& u = r.url;
    const uint16_t usual = default_port(u.scheme);
    if (!usual || u.host.empty() || !is_word(u.host) || !is_word(u.path) || !is_word(u.query) || !is_token(r.method)) return false;
    out = r.method + ' ';
    if (u.path.empty() || (u.path[0] != '/' && !(u.path == "*" && r.method == "OPTIONS"))) out += '/';
    out += u.path;
    if (!u.query.empty()) (out += '?') += u.query;
    out += " HTTP/1.1\r\n";
    if (!find_header(r.headers, "Host")) {                          // the first line after the request, where old servers look for it
        std::string host = u.host.find(':') != u.host.npos ? '[' + u.host + ']' : u.host;
        if (u.port && u.port != usual) host += ':' + std::to_string(u.port);
        line(out, "Host", host);
    }
    for (const auto& [name, value] : r.headers) {
        if (!is_token(name) || value.find_first_of(std::string_view("\r\n\0", 3)) != value.npos) return false;
        if (same(name, "Content-Length") || same(name, "Transfer-Encoding") || same(name, "Connection")) continue;
        line(out, name, value);
    }
    if (!u.user.empty() && !find_header(r.headers, "Authorization")) line(out, "Authorization", "Basic " + base64(unescaped(u.user) + ':' + unescaped(u.password)));
    if (!r.body.empty() || r.method == "POST" || r.method == "PUT" || r.method == "PATCH") line(out, "Content-Length", std::to_string(r.body.size()));
    line(out, "Connection", "close");
    out += "\r\n";
    return true;
}

}  // namespace nue::legacy::host_sockets::http
