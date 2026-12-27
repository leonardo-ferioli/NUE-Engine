#include "code_page.hpp"

#include <algorithm>
#include <iterator>

namespace nue::legacy::xbox::loader {
namespace {
constexpr uint16_t kFrom80[32] = {0x20AC, 0x0081, 0x201A, 0x0192, 0x201E, 0x2026, 0x2020, 0x2021, 0x02C6, 0x2030, 0x0160, 0x2039, 0x0152, 0x008D, 0x017D, 0x008F,
                                  0x0090, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014, 0x02DC, 0x2122, 0x0161, 0x203A, 0x0153, 0x009D, 0x017E, 0x0178};
constexpr uint32_t kNotUtf8 = ~0u;

// The character at `at`, which moves on to the next.
uint32_t next(std::string_view s, size_t& at) {
    const uint32_t lead = uint8_t(s[at]);
    const unsigned more = lead < 0x80 ? 0 : lead < 0xC2 ? 4 : lead < 0xE0 ? 1 : lead < 0xF0 ? 2 : lead < 0xF5 ? 3 : 4;
    if (more == 4 || s.size() - at <= more) return kNotUtf8;
    uint32_t c = more == 0 ? lead : lead & (0x3Fu >> more);
    for (unsigned n = 1; n <= more; ++n) {
        const uint32_t byte = uint8_t(s[at + n]);
        if ((byte & 0xC0) != 0x80) return kNotUtf8;
        c = c << 6 | (byte & 0x3F);
    }
    if ((more == 2 && c < 0x800) || (more == 3 && (c < 0x10000 || c > 0x10FFFF)) || (c >= 0xD800 && c < 0xE000)) return kNotUtf8;
    at += more + 1;
    return c;
}
}  // namespace

void append_utf8(std::string& s, uint32_t c) {
    if (c < 0x80) s += char(c);
    else if (c < 0x800) { s += char(0xC0 | c >> 6); s += char(0x80 | (c & 63)); }
    else if (c < 0x10000) { s += char(0xE0 | c >> 12); s += char(0x80 | (c >> 6 & 63)); s += char(0x80 | (c & 63)); }
    else { s += char(0xF0 | c >> 18); s += char(0x80 | (c >> 12 & 63)); s += char(0x80 | (c >> 6 & 63)); s += char(0x80 | (c & 63)); }
}

std::string to_utf8(std::string_view console) {
    std::string s;
    for (const char c : console) {
        const uint8_t byte = uint8_t(c);
        append_utf8(s, byte >= 0x80 && byte < 0xA0 ? kFrom80[byte - 0x80] : byte);
    }
    return s;
}

bool to_console(std::string_view text, std::string& console) {
    console.clear();
    bool all = true;
    for (size_t at = 0; at < text.size();) {
        const uint32_t c = next(text, at);
        if (c == kNotUtf8) { console = text; return true; }
        if (c < 0x80 || (c >= 0xA0 && c < 0x100)) { console += char(c); continue; }
        const auto* found = std::find(std::begin(kFrom80), std::end(kFrom80), c);
        if (found == std::end(kFrom80)) all = false;
        else console += char(0x80 + (found - std::begin(kFrom80)));
    }
    return all;
}

std::string folded(std::string_view console) {
    std::string s(console);
    for (char& c : s) {
        const uint8_t byte = uint8_t(c);
        if ((byte >= 'a' && byte <= 'z') || (byte >= 0xE0 && byte < 0xFF && byte != 0xF7)) c = char(byte - 0x20);
    }
    return s;
}

}  // namespace nue::legacy::xbox::loader
