#include "emit/flow_function.hpp"

#include <cstdio>

namespace nue::legacy::sh::recomp {

std::string hex(uint32_t v) {
    char text[16];
    std::snprintf(text, sizeof text, "0x%08X", unsigned(v));
    return text;
}
std::string hex_u(uint32_t v) { return hex(v) + "u"; }

void append(Lines& to, const Lines& more) { to.insert(to.end(), more.begin(), more.end()); }

std::string in_braces(const Lines& lines) {
    size_t length = 0;
    bool apart = false;                                          // a comment, or a block of its own
    for (const std::string& l : lines) {
        length += l.size() + 1;
        apart |= l.find("//") != std::string::npos || l.find('\n') != std::string::npos;
    }
    std::string out = "{";
    if (!apart && length <= 110) {
        for (const std::string& l : lines) out += " " + l;
        return out + " }";
    }
    for (const std::string& l : lines) {
        out += "\n    ";
        for (char c : l) { out += c; if (c == '\n') out += "    "; }
    }
    return out + "\n}";
}

}  // namespace nue::legacy::sh::recomp
