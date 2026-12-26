// Addresses as text, in the forms Windows reads and writes.
#include "address/address.hpp"
#include "errors.hpp"

#include <charconv>
#include <cstdio>

namespace nue::legacy::xone::net {

static int digit(char c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : 99; }

bool parse_v4_loose(std::string_view s, uint32_t& out) {
    uint32_t parts[4] = {};
    unsigned count = 0;
    size_t i = 0;
    for (;;) {                                              // up to four numbers in decimal, octal or hexadecimal; the last one takes the bytes that are left
        int base = 10;
        bool any = false;
        if (i < s.size() && s[i] == '0') {
            base = 8;
            any = true;
            ++i;
            if (i < s.size() && (s[i] == 'x' || s[i] == 'X')) { base = 16; any = false; ++i; }
        }
        uint64_t v = 0;
        for (; i < s.size() && digit(s[i]) < base; ++i) { v = v * unsigned(base) + unsigned(digit(s[i])); any = true; if (v > 0xFFFFFFFF) return false; }
        if (!any || count == 4) return false;
        parts[count++] = uint32_t(v);
        if (i == s.size() || s[i] == ' ') break;            // what follows a space is not read
        if (s[i++] != '.') return false;
    }
    uint32_t v = parts[count - 1];
    if (count > 1 && v >> (8 * (5 - count))) return false;
    for (unsigned k = 0; k + 1 < count; ++k) { if (parts[k] > 255) return false; v |= parts[k] << (24 - 8 * k); }
    out = swap32(v);
    return true;
}

bool parse_v4(std::string_view s, uint32_t& out) {
    uint32_t v = 0;
    unsigned count = 0;
    for (size_t i = 0; ; ) {
        const size_t start = i;
        unsigned part = 0;
        for (; i < s.size() && s[i] >= '0' && s[i] <= '9' && i - start < 3; ++i) part = part * 10 + unsigned(s[i] - '0');
        if (i == start || part > 255 || (i - start > 1 && s[start] == '0')) return false;
        v = v << 8 | part;
        if (++count == 4) { if (i != s.size()) return false; break; }
        if (i == s.size() || s[i++] != '.') return false;
    }
    out = swap32(v);
    return true;
}

bool parse_v6(std::string_view s, uint8_t (&out)[16], uint32_t& scope) {
    scope = 0;
    if (const size_t at = s.find('%'); at != s.npos) {
        const auto r = std::from_chars(s.data() + at + 1, s.data() + s.size(), scope);
        if (r.ec != std::errc() || r.ptr != s.data() + s.size()) return false;
        s = s.substr(0, at);
    }
    uint8_t bytes[16] = {};
    int filled = 0, gap = -1;
    size_t i = 0;
    if (s.size() >= 2 && s[0] == ':' && s[1] == ':') { gap = 0; i = 2; }
    while (i < s.size()) {
        if (filled > 14) return false;
        const size_t start = i;
        unsigned v = 0;
        for (; i < s.size() && digit(s[i]) < 16 && i - start < 4; ++i) v = v * 16 + unsigned(digit(s[i]));
        if (i == start) return false;
        if (i < s.size() && s[i] == '.') {                  // the last four bytes as an IPv4 address
            uint32_t v4;
            if (filled > 12 || !parse_v4(s.substr(start), v4)) return false;
            std::memcpy(bytes + filled, &v4, 4);
            filled += 4;
            break;
        }
        bytes[filled++] = uint8_t(v >> 8);
        bytes[filled++] = uint8_t(v);
        if (i == s.size()) break;
        if (s[i++] != ':') return false;
        if (i < s.size() && s[i] == ':') { if (gap >= 0) return false; gap = filled; ++i; }
        else if (i == s.size()) return false;
    }
    if (gap < 0 ? filled != 16 : filled > 14) return false;
    std::memset(out, 0, 16);
    if (gap < 0) gap = filled;
    std::memcpy(out, bytes, size_t(gap));
    std::memcpy(out + 16 - (filled - gap), bytes + gap, size_t(filled - gap));
    return true;
}

std::string text_v4(uint32_t v) {
    char t[16];
    v = swap32(v);
    std::snprintf(t, sizeof t, "%u.%u.%u.%u", v >> 24, v >> 16 & 255, v >> 8 & 255, v & 255);
    return t;
}
std::string text_v6(const uint8_t (&b)[16], uint32_t scope) {
    uint16_t words[8];
    for (int i = 0; i < 8; ++i) words[i] = uint16_t(b[2 * i] << 8 | b[2 * i + 1]);
    // IPv4 at the end: mapped (::ffff:), compatible (::a.b.c.d), translated (::ffff:0:) and ISATAP (:0:5efe:) addresses
    bool zeros4 = true, zeros5 = true;
    for (int i = 0; i < 5; ++i) { zeros5 &= words[i] == 0; if (i < 4) zeros4 &= words[i] == 0; }
    const bool dotted = (zeros5 && words[5] == 0xFFFF) || (zeros5 && words[5] == 0 && words[6] != 0) || (zeros4 && words[4] == 0xFFFF && words[5] == 0) || ((words[4] & 0xFDFF) == 0 && words[5] == 0x5EFE);
    const int count = dotted ? 6 : 8;
    int best = -1, length = 1;                              // the longest run of two zeros or more
    for (int i = 0; i < count; ) {
        int n = 0;
        while (i + n < count && !words[i + n]) ++n;
        if (n > length) { best = i; length = n; }
        i += n ? n : 1;
    }
    std::string r;
    char t[8];
    for (int i = 0; i < count; ) {
        if (i == best) { r += "::"; i += length; continue; }
        if (!r.empty() && r.back() != ':') r += ':';
        std::snprintf(t, sizeof t, "%x", words[i++]);
        r += t;
    }
    if (dotted) { uint32_t v; std::memcpy(&v, b + 12, 4); if (r.empty() || r.back() != ':') r += ':'; r += text_v4(v); }
    if (scope) r += '%' + std::to_string(scope);
    return r;
}

}  // namespace nue::legacy::xone::net
