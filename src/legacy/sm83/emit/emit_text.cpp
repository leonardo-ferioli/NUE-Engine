#include "emit/emit_text.hpp"

#include <algorithm>
#include <cstdarg>
#include <cstdio>

namespace nue::legacy::sm83::recomp {

std::string print(const char* format, ...) {
    char line[512];
    va_list values;
    va_start(values, format);
    const int length = std::vsnprintf(line, sizeof line, format, values);
    va_end(values);
    return std::string(line, line + std::clamp<int>(length, 0, int(sizeof line) - 1));
}

std::string comment(const std::string& text) {
    std::string out = text;
    for (char& c : out) if (static_cast<unsigned char>(c) < 0x20 || c == '\\' || static_cast<unsigned char>(c) > 0x7E) c = '?';
    return out;
}

}  // namespace nue::legacy::sm83::recomp
