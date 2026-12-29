// URLs, as RFC 3986 takes them apart and puts them together.
#include "http/text.hpp"
#include "nue_legacy/host_sockets/http.hpp"

#include <charconv>
#include <system_error>
#include <utility>

namespace nue::legacy::host_sockets {
namespace {
using namespace http;

// The length of "http" in "http://...": letters, digits, + - . up to a colon. 0: there is no scheme.
size_t scheme_of(std::string_view s) {
    if (s.empty() || !letter(s[0])) return 0;
    size_t i = 1;
    while (i < s.size() && (letter(s[i]) || digit(s[i]) || s[i] == '+' || s[i] == '-' || s[i] == '.')) ++i;
    return i < s.size() && s[i] == ':' ? i : 0;
}
// Cuts `s` at the first `mark` and gives what follows it.
std::string_view tail(std::string_view& s, char mark, bool* there = nullptr) {
    const size_t at = s.find(mark);
    if (there) *there = at != s.npos;
    if (at == s.npos) return {};
    const std::string_view rest = s.substr(at + 1);
    s = s.substr(0, at);
    return rest;
}
// "/a/b/../c/./d" is "/a/c/d"
std::string without_dots(std::string_view path) {
    std::string out;
    while (!path.empty()) {                                 // one "/segment" after the other
        const size_t end = std::min(path.find('/', 1), path.size());
        const std::string_view segment = path.substr(0, end);
        path.remove_prefix(end);
        const bool last = path.empty();
        if (segment == "/." || segment == "/..") {
            if (segment == "/..") out.resize(out.rfind('/') == out.npos ? 0 : out.rfind('/'));
            if (last) out += '/';
        } else {
            out += segment;
        }
    }
    return out;
}
}  // namespace

uint16_t default_port(std::string_view scheme) { return same(scheme, "http") ? 80 : same(scheme, "https") ? 443 : 0; }

bool parse(std::string_view s, Url& out) {
    const size_t scheme = scheme_of(s);
    if (!scheme || !is_word(s) || s.substr(scheme, 3) != "://") return false;
    Url u;
    for (const char c : s.substr(0, scheme)) u.scheme += lower(c);
    s.remove_prefix(scheme + 3);
    u.fragment = tail(s, '#');
    u.query = tail(s, '?');
    const size_t slash = std::min(s.find('/'), s.size());
    if (slash != s.size()) u.path = s.substr(slash);
    std::string_view host = s.substr(0, slash);             // user:password@host:port
    if (const size_t at = host.rfind('@'); at != host.npos) {
        std::string_view user = host.substr(0, at);
        host.remove_prefix(at + 1);
        u.password = tail(user, ':');
        u.user = user;
    }
    std::string_view port;
    if (host.substr(0, 1) == "[") {
        const size_t end = host.find(']');
        if (end == host.npos) return false;
        port = host.substr(end + 1);
        host = host.substr(1, end - 1);
        Address a;
        if (!parse(host, a) || !a.v6 || (!port.empty() && port[0] != ':')) return false;
        if (!port.empty()) port.remove_prefix(1);
    } else {
        port = tail(host, ':');
    }
    if (host.empty()) return false;
    u.host = host;
    if (!port.empty()) {
        const auto r = std::from_chars(port.data(), port.data() + port.size(), u.port);
        if (r.ec != std::errc() || r.ptr != port.data() + port.size() || !u.port) return false;
    }
    out = std::move(u);
    return true;
}

std::string text(const Url& u) {
    std::string s = u.scheme + "://";
    if (!u.user.empty() || !u.password.empty()) {
        s += u.user;
        if (!u.password.empty()) s += ':' + u.password;
        s += '@';
    }
    s += u.host.find(':') != u.host.npos ? '[' + u.host + ']' : u.host;
    if (u.port) s += ':' + std::to_string(u.port);
    s += u.path;
    if (!u.query.empty()) s += '?' + u.query;
    if (!u.fragment.empty()) s += '#' + u.fragment;
    return s;
}

bool resolve(const Url& base, std::string_view s, Url& out) {
    if (!is_word(s)) return false;
    if (scheme_of(s)) return parse(s, out);
    if (s.substr(0, 2) == "//") return parse(base.scheme + ':' + std::string(s), out);
    Url u = base;
    u.fragment = tail(s, '#');
    bool query = false;
    const std::string_view asked = tail(s, '?', &query);
    if (query || !s.empty()) u.query = asked;
    if (!s.empty()) {
        const std::string whole = s[0] == '/' ? std::string(s) : base.path.substr(0, base.path.rfind('/') + 1) + std::string(s);
        u.path = without_dots(whole[0] == '/' ? whole : '/' + whole);
    }
    out = std::move(u);
    return true;
}

}  // namespace nue::legacy::host_sockets
