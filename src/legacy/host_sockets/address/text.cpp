// Addresses as text: the dotted form of IPv4, and RFC 4291's forms of IPv6, written as RFC 5952 wants them.
#include "nue_legacy/host_sockets/address.hpp"

#include <algorithm>
#include <charconv>
#include <cstddef>
#include <cstdio>
#include <system_error>

namespace nue::legacy::host_sockets {
namespace {

bool parse_v4(std::string_view s, uint8_t* out) {
    size_t i = 0;
    for (int part = 0; part < 4; ++part) {
        if (part && (i == s.size() || s[i++] != '.')) return false;
        const size_t start = i;
        unsigned v = 0;
        for (; i < s.size() && s[i] >= '0' && s[i] <= '9' && i - start < 3; ++i) v = v * 10 + unsigned(s[i] - '0');
        if (i == start || v > 255 || (i - start > 1 && s[start] == '0')) return false;        // "010" is 8 for some and 10 for others
        out[part] = uint8_t(v);
    }
    return i == s.size();
}

template <class T> bool number(std::string_view s, T& out, int base) {
    const auto r = std::from_chars(s.data(), s.data() + s.size(), out, base);
    return !s.empty() && r.ec == std::errc() && r.ptr == s.data() + s.size();
}

// Words between colons, one "::" that stands for as many zeros as are missing, and perhaps the last four bytes in the form of IPv4.
bool parse_v6(std::string_view s, std::array<uint8_t, 16>& out) {
    std::array<uint8_t, 16> bytes{};
    constexpr size_t kNowhere = 99;
    size_t filled = 0, gap = kNowhere;                              // where the "::" was
    if (s.substr(0, 2) == "::") { gap = 0; s.remove_prefix(2); }
    while (!s.empty()) {
        const size_t end = std::min(s.find(':'), s.size());
        const std::string_view word = s.substr(0, end);
        if (word.find('.') != word.npos) {
            if (end != s.size() || filled > 12 || !parse_v4(word, bytes.data() + filled)) return false;
            filled += 4;
            break;
        }
        uint16_t v = 0;
        if (word.size() > 4 || filled > 14 || !number(word, v, 16)) return false;
        bytes[filled++] = uint8_t(v >> 8);
        bytes[filled++] = uint8_t(v);
        s.remove_prefix(end);
        if (s.empty()) break;
        s.remove_prefix(1);
        if (s.empty()) return false;                                // "1:"
        if (s[0] == ':') {
            if (gap != kNowhere) return false;
            gap = filled;
            s.remove_prefix(1);
        }
    }
    if (gap == kNowhere ? filled != 16 : filled > 14) return false;
    if (gap != kNowhere) {
        std::copy_backward(bytes.begin() + ptrdiff_t(gap), bytes.begin() + ptrdiff_t(filled), bytes.end());
        std::fill(bytes.begin() + ptrdiff_t(gap), bytes.end() - ptrdiff_t(filled - gap), uint8_t(0));
    }
    out = bytes;
    return true;
}

std::string text_v4(const uint8_t* b) {
    char t[16];
    std::snprintf(t, sizeof t, "%u.%u.%u.%u", b[0], b[1], b[2], b[3]);
    return t;
}
}  // namespace

bool parse(std::string_view s, Address& out) {
    Address a;
    if (s.find(':') == s.npos) {
        if (!parse_v4(s, a.bytes.data())) return false;
    } else {
        a.v6 = true;
        if (const size_t at = s.find('%'); at != s.npos) {
            if (!number(s.substr(at + 1), a.scope, 10)) return false;
            s = s.substr(0, at);
        }
        if (!parse_v6(s, a.bytes)) return false;
    }
    out = a;
    return true;
}

std::string text(const Address& a) {
    if (!a.v6) return text_v4(a.bytes.data());
    if (a.is_mapped()) return "::ffff:" + text_v4(a.bytes.data() + 12);
    const auto word = [&](int i) { return unsigned(a.bytes[size_t(2 * i)] << 8 | a.bytes[size_t(2 * i + 1)]); };
    int zeros = -1, length = 1;                                     // the first of the longest runs of two zeros or more becomes "::"
    for (int i = 0; i < 8;) {
        int n = 0;
        while (i + n < 8 && !word(i + n)) ++n;
        if (n > length) { zeros = i; length = n; }
        i += n ? n : 1;
    }
    std::string r;
    for (int i = 0; i < 8;) {
        if (i == zeros) { r += "::"; i += length; continue; }
        if (!r.empty() && r.back() != ':') r += ':';
        char t[8];
        std::snprintf(t, sizeof t, "%x", word(i++));
        r += t;
    }
    if (a.scope) r += '%' + std::to_string(a.scope);
    return r;
}

}  // namespace nue::legacy::host_sockets
