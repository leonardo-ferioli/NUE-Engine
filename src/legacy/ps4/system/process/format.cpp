#include "process/format.hpp"

#include <algorithm>
#include <cinttypes>
#include <cstdio>

namespace nue::legacy::ps4::system::process {
namespace {

struct Spec {
    bool left = false, plus = false, space = false, alternate = false, zeros = false;
    int width = 0, precision = -1;
    char size = 0;                                                          // H: hh, h, l (also ll, j, t, z, q), L
};

std::string flags_of(const Spec& s) {
    std::string f = "%";
    if (s.left) f += '-';
    if (s.plus) f += '+';
    if (s.space) f += ' ';
    if (s.alternate) f += '#';
    if (s.zeros) f += '0';
    return f;
}
template <class T> void print(std::string& out, const std::string& how, const Spec& s, T value) {
    char fixed[128];
    const int n = std::snprintf(fixed, sizeof fixed, how.c_str(), s.width, s.precision, value);
    if (n < 0) return;
    if (size_t(n) < sizeof fixed) { out.append(fixed, size_t(n)); return; }
    std::string longer(size_t(n) + 1, 0);
    std::snprintf(longer.data(), longer.size(), how.c_str(), s.width, s.precision, value);
    out.append(longer.data(), size_t(n));
}
void pad(std::string& out, const Spec& s, const std::string& text) {
    const size_t missing = s.width > 0 && size_t(s.width) > text.size() ? size_t(s.width) - text.size() : 0;
    if (!s.left) out.append(missing, ' ');
    out += text;
    if (s.left) out.append(missing, ' ');
}
void append_utf8(std::string& out, uint32_t c) {
    if (c < 0x80) out += char(c);
    else if (c < 0x800) { out += char(0xC0 | c >> 6); out += char(0x80 | (c & 63)); }
    else if (c < 0x10000) { out += char(0xE0 | c >> 12); out += char(0x80 | (c >> 6 & 63)); out += char(0x80 | (c & 63)); }
    else { out += char(0xF0 | (c >> 18 & 7)); out += char(0x80 | (c >> 12 & 63)); out += char(0x80 | (c >> 6 & 63)); out += char(0x80 | (c & 63)); }
}
int number(const char*& p) {
    int v = 0;
    while (*p >= '0' && *p <= '9') { if (v < 4096) v = v * 10 + (*p - '0'); ++p; }
    return std::min(v, 4096);
}

int64_t signed_argument(const Spec& s, VarArgs& a) {
    if (s.size == 'l') return a.get<int64_t>();
    const int32_t v = a.get<int32_t>();
    return s.size == 'H' ? int64_t(int8_t(v)) : s.size == 'h' ? int64_t(int16_t(v)) : v;
}
uint64_t unsigned_argument(const Spec& s, VarArgs& a) {
    if (s.size == 'l') return a.get<uint64_t>();
    const uint32_t v = a.get<uint32_t>();
    return s.size == 'H' ? uint8_t(v) : s.size == 'h' ? uint16_t(v) : v;
}

void text_argument(std::string& out, const Spec& s, VarArgs& a) {
    const size_t most = s.precision < 0 ? SIZE_MAX : size_t(s.precision);
    std::string text;
    if (s.size == 'l') {
        const char32_t* p = a.get<const char32_t*>();
        if (!p) text = "(null)";
        else for (size_t i = 0; i < most && p[i]; ++i) append_utf8(text, uint32_t(p[i]));
    } else {
        const char* p = a.get<const char*>();
        if (!p) p = "(null)";
        for (size_t i = 0; i < most && p[i]; ++i) text += p[i];
    }
    pad(out, s, text);
}

// Everything between the % and its letter. False: the text ends there.
bool read_spec(const char*& p, Spec& s, VarArgs& a) {
    for (;; ++p) {
        if (*p == '-') s.left = true;
        else if (*p == '+') s.plus = true;
        else if (*p == ' ') s.space = true;
        else if (*p == '#') s.alternate = true;
        else if (*p == '0') s.zeros = true;
        else break;
    }
    if (*p == '*') {
        ++p;
        s.width = std::clamp(a.get<int32_t>(), -4096, 4096);
        if (s.width < 0) { s.left = true; s.width = -s.width; }
    } else s.width = number(p);
    if (*p == '.') {
        ++p;
        if (*p == '*') { ++p; s.precision = std::clamp(a.get<int32_t>(), -1, 4096); }
        else s.precision = number(p);
    }
    for (;; ++p) {
        if (*p == 'h') s.size = s.size == 'h' ? 'H' : 'h';
        else if (*p == 'l' || *p == 'j' || *p == 't' || *p == 'z' || *p == 'q') s.size = 'l';
        else if (*p == 'L') s.size = 'L';
        else break;
    }
    return *p != 0;
}

}  // namespace

std::string format(const char* p, VarArgs& a) {
    std::string out;
    if (!p) return "(null)";
    while (*p) {
        if (*p != '%') { out += *p++; continue; }
        ++p;
        Spec s;
        if (!read_spec(p, s, a)) break;
        const char letter = *p++;
        switch (letter) {
        case '%': out += '%'; break;
        case 'd': case 'i': print(out, flags_of(s) + "*.*" PRId64, s, signed_argument(s, a)); break;
        case 'u': print(out, flags_of(s) + "*.*" PRIu64, s, unsigned_argument(s, a)); break;
        case 'o': print(out, flags_of(s) + "*.*" PRIo64, s, unsigned_argument(s, a)); break;
        case 'x': print(out, flags_of(s) + "*.*" PRIx64, s, unsigned_argument(s, a)); break;
        case 'X': print(out, flags_of(s) + "*.*" PRIX64, s, unsigned_argument(s, a)); break;
        case 'p': {
            s.alternate = true;
            const uint64_t v = a.get<uint64_t>();
            if (v) print(out, flags_of(s) + "*.*" PRIx64, s, v);
            else pad(out, s, "0x0");
            break;
        }
        case 'e': case 'E': case 'f': case 'F': case 'g': case 'G': case 'a': case 'A':
            if (s.size == 'L') { out += '?'; return out + p; }              // where the next argument is, is not known without this one
            print(out, flags_of(s) + "*.*" + letter, s, a.get<double>());
            break;
        case 'c': {
            std::string one;
            if (s.size == 'l') append_utf8(one, a.get<uint32_t>());
            else one = char(a.get<int32_t>());
            pad(out, s, one);
            break;
        }
        case 's': text_argument(out, s, a); break;
        case 'n': a.get<uint64_t>(); break;
        default: out += '%'; out += letter; break;
        }
    }
    return out;
}

}  // namespace nue::legacy::ps4::system::process
