// Names against a mask. FATX has no short names, so a mask is only its characters, `*` and `?`; `*.*` is the one with a meaning of its own: everything, with a '.' or without.
#include "io/volume.hpp"

namespace nue::legacy::xbox::system::io {

bool matches(std::string_view name, std::string_view mask) {
    if (mask.empty() || mask == "*" || mask == "*.*") return true;
    const auto same = [](char a, char b) {
        const auto low = [](char c) { return c >= 'A' && c <= 'Z' ? char(c + 32) : c; };
        return b == '?' || low(a) == low(b);
    };
    size_t n = 0, m = 0, star = std::string_view::npos, from = 0;   // the last '*', and what it takes so far
    while (n < name.size()) {
        if (m < mask.size() && mask[m] == '*') { star = m++; from = n; }
        else if (m < mask.size() && same(name[n], mask[m])) { ++n; ++m; }
        else if (star != std::string_view::npos) { m = star + 1; n = ++from; }
        else return false;
    }
    while (m < mask.size() && mask[m] == '*') ++m;
    return m == mask.size();
}

}  // namespace nue::legacy::xbox::system::io
