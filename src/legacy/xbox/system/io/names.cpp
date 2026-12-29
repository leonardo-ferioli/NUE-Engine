// Names of files. The console has 8-bit characters, 42 of them on its hard disk, and keeps the case of a name without caring for it. The host has UTF-8, and Windows keeps some
// names for itself: those get a '%' and two digits for a character, on every host, so that a folder of saves can move from one to another.
#include "io/volume.hpp"

#include <algorithm>

namespace nue::legacy::xbox::system::io {
namespace {
constexpr std::string_view kDigits = "0123456789ABCDEF";
int digit(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    return -1;
}
bool is_escape(std::string_view s, size_t at) { return s[at] == '%' && at + 2 < s.size() && digit(s[at + 1]) >= 0 && digit(s[at + 2]) >= 0; }

// CON, PRN, AUX, NUL, COM1 to COM9, LPT1 to LPT9, also with something behind a '.'
bool reserved(std::string_view name) {
    std::string stem = Objects::key(name.substr(0, name.find('.')));
    while (!stem.empty() && stem.back() == ' ') stem.pop_back();
    if (stem == "con" || stem == "prn" || stem == "aux" || stem == "nul") return true;
    return stem.size() == 4 && (stem.starts_with("com") || stem.starts_with("lpt")) && stem[3] >= '1' && stem[3] <= '9';
}
std::string escaped(std::string_view name) {
    std::string out;
    for (size_t n = 0; n < name.size(); ++n) {
        const char c = name[n];
        const bool last = n + 1 == name.size();
        if (is_escape(name, n) || (last && (c == '.' || c == ' ')) || (n == 0 && reserved(name)) || c == 0x7F) {
            out += '%';
            out += kDigits[uint8_t(c) >> 4];
            out += kDigits[uint8_t(c) & 15];
        } else out += c;
    }
    return out;
}
std::string unescaped(std::string_view name) {
    std::string out;
    for (size_t n = 0; n < name.size(); ++n) {
        if (!is_escape(name, n)) { out += name[n]; continue; }
        out += char(digit(name[n + 1]) << 4 | digit(name[n + 2]));
        n += 2;
    }
    return out;
}
}  // namespace

std::string utf8(std::string_view s) {
    std::string out;
    for (const char c : s) {
        const uint8_t b = uint8_t(c);
        if (b < 0x80) out += c;
        else { out += char(0xC0 | b >> 6); out += char(0x80 | (b & 0x3F)); }
    }
    return out;
}
bool latin1(std::string_view s, std::string& out) {
    out.clear();
    for (size_t n = 0; n < s.size(); ++n) {
        const uint8_t b = uint8_t(s[n]);
        if (b < 0x80) { out += s[n]; continue; }
        if ((b != 0xC2 && b != 0xC3) || n + 1 == s.size()) return false;
        out += char((b & 3) << 6 | (uint8_t(s[++n]) & 0x3F));
    }
    return true;
}

bool good_name(std::string_view name) {
    if (name.empty() || name.size() > kFatxName || name == "." || name == "..") return false;
    return std::none_of(name.begin(), name.end(), [](char c) { return uint8_t(c) < 32 || std::string_view("\"*/:<>?\\|").find(c) != std::string_view::npos; });
}
NtStatus check_path(const Volume& v, std::string_view path) {
    if (path.size() > kFatxPath && v.kind == Volume::Kind::Fatx) return kStatusObjectNameInvalid;
    if (path.size() <= 1) return kStatusSuccess;
    if (path.back() == '\\') path.remove_suffix(1);
    for (size_t begin = 1;;) {
        const size_t end = std::min(path.find('\\', begin), path.size());
        const std::string_view name = path.substr(begin, end - begin);
        if (name.empty()) return kStatusObjectNameInvalid;
        if (v.kind == Volume::Kind::Fatx && !good_name(name)) return kStatusObjectNameInvalid;
        // On a disc such a name is only one that is not there. The host would take these for something else.
        if (name == "." || name == ".." || name.find_first_of("/:") != std::string_view::npos) return end == path.size() ? kStatusObjectNameNotFound : kStatusObjectPathNotFound;
        if (end == path.size()) return kStatusSuccess;
        begin = end + 1;
    }
}

std::string host_path(const Volume& v, std::string_view path) {
    std::string out = v.folder;
    for (size_t begin = 1; begin < path.size();) {
        const size_t end = std::min(path.find('\\', begin), path.size());
        const std::string_view name = path.substr(begin, end - begin);
        if (!out.empty() && out.back() != ':' && out.back() != '/') out += '/';
        out += utf8(v.kind == Volume::Kind::Fatx ? escaped(name) : std::string(name));
        begin = end + 1;
    }
    return out;
}
bool console_name(const Volume& v, std::string_view host, std::string& name) {
    if (!latin1(host, name)) return false;
    if (v.kind != Volume::Kind::Fatx) return true;
    if (const std::string plain = unescaped(name); plain != name && Objects::key(escaped(plain)) == Objects::key(name)) name = plain;
    return good_name(name) && Objects::key(utf8(escaped(name))) == Objects::key(host);      // else the title would not find it again under this name
}
std::string_view parent_of(std::string_view path) {
    const size_t last = path.rfind('\\');
    return last == 0 || last == std::string_view::npos ? std::string_view("\\") : path.substr(0, last);
}

}  // namespace nue::legacy::xbox::system::io
