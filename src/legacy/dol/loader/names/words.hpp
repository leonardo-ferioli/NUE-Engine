// Words of a line of text, for the readers of maps and lists.
#pragma once
#include <cstdint>
#include <string_view>

namespace nue::legacy::dol::loader {

inline constexpr std::string_view kBlanks = " \t";

inline std::string_view trim(std::string_view s) {
    const size_t from = s.find_first_not_of(" \t\r");
    return from == std::string_view::npos ? std::string_view() : s.substr(from, s.find_last_not_of(" \t\r") - from + 1);
}
// The next line of `text`, without its end, and `text` behind it.
inline std::string_view take_line(std::string_view& text) {
    const size_t end = text.find('\n');
    const std::string_view line = text.substr(0, end);
    text = end == std::string_view::npos ? std::string_view() : text.substr(end + 1);
    return line;
}
// The next word of `rest`, and `rest` from the word after it on.
inline std::string_view take_word(std::string_view& rest) {
    rest = trim(rest);
    const std::string_view word = rest.substr(0, rest.find_first_of(kBlanks));
    rest = trim(rest.substr(word.size()));
    return word;
}
inline bool hexadecimal(std::string_view word, uint32_t& value) {
    if (word.starts_with("0x") || word.starts_with("0X")) word.remove_prefix(2);
    if (word.empty() || word.size() > 8) return false;
    uint32_t v = 0;
    for (const char c : word) {
        const int digit = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
        if (digit < 0) return false;
        v = v << 4 | uint32_t(digit);
    }
    value = v;
    return true;
}
inline bool decimal(std::string_view word) { return !word.empty() && word.find_first_not_of("0123456789") == std::string_view::npos; }
inline bool dots(std::string_view word) { return !word.empty() && word.find_first_not_of('.') == std::string_view::npos; }

}  // namespace nue::legacy::dol::loader
