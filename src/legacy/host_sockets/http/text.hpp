// Small things of HTTP's text.
#pragma once
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

namespace nue::legacy::host_sockets::http {

constexpr char lower(char c) { return c >= 'A' && c <= 'Z' ? char(c + 32) : c; }
inline bool same(std::string_view a, std::string_view b) {          // capitals or not
    return std::equal(a.begin(), a.end(), b.begin(), b.end(), [](char x, char y) { return lower(x) == lower(y); });
}
inline std::string_view trimmed(std::string_view s) {
    const size_t start = s.find_first_not_of(" \t");
    return start == s.npos ? std::string_view() : s.substr(start, s.find_last_not_of(" \t") - start + 1);
}
constexpr bool digit(char c) { return c >= '0' && c <= '9'; }
constexpr bool letter(char c) { return lower(c) >= 'a' && lower(c) <= 'z'; }
// Methods and the names of headers are made of these.
inline bool is_token(std::string_view s) {
    return !s.empty() && std::all_of(s.begin(), s.end(), [](char c) { return digit(c) || letter(c) || std::string_view("!#$%&'*+-.^_`|~").find(c) != std::string_view::npos; });
}
// Nothing that would end a line or a word of the request: a URL with such characters would write a second request.
inline bool is_word(std::string_view s) { return std::none_of(s.begin(), s.end(), [](char c) { return uint8_t(c) <= 0x20 || c == 0x7F; }); }

}  // namespace nue::legacy::host_sockets::http
