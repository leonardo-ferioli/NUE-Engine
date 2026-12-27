#include "nue_legacy/ppc/format.hpp"

#include <algorithm>
#include <cstdio>

namespace nue::legacy::ppc {
namespace {

enum class Length { Int, Char, Short, Long, LongLong };

struct Conversion {
    bool minus = false, plus = false, space = false, alternate = false, zero = false;
    int width = 0, precision = -1;
    Length length = Length::Int;
    char kind = 0;
};

// Reads what follows a '%'; the arguments of '*' are taken here. False: it is no conversion, and nothing was taken that matters.
bool read(const char*& p, Conversion& c, FormatReader& reader) {
    for (;; ++p) {
        if (*p == '-') c.minus = true;
        else if (*p == '+') c.plus = true;
        else if (*p == ' ') c.space = true;
        else if (*p == '#') c.alternate = true;
        else if (*p == '0') c.zero = true;
        else break;
    }
    const auto number = [&](int& to) {
        if (*p == '*') { to = int(int32_t(reader.word())); ++p; return; }
        to = 0;
        while (*p >= '0' && *p <= '9') to = std::min(to * 10 + (*p++ - '0'), 1 << 16);
    };
    number(c.width);
    if (c.width < 0) { c.minus = true; c.width = c.width < -(1 << 16) ? 1 << 16 : -c.width; }
    if (*p == '.') { ++p; number(c.precision); if (c.precision < 0) c.precision = -1; }
    switch (*p) {
        case 'h': c.length = Length::Short; if (*++p == 'h') { c.length = Length::Char; ++p; } break;
        case 'l': c.length = Length::Long; if (*++p == 'l') { c.length = Length::LongLong; ++p; } break;
        case 'q': case 'j': c.length = Length::LongLong; ++p; break;
        case 'L': c.length = Length::LongLong; ++p; break;                  // long double is a double here
        case 'z': case 't': ++p; break;                                     // size_t has 32 bits on every console of the family
        default: break;
    }
    c.kind = *p;
    if (!c.kind) return false;
    ++p;
    return true;
}

std::string host_spec(const Conversion& c, const char* length, char kind) {     // the same conversion for the host's printf; width and precision travel as arguments
    std::string s = "%";
    if (c.minus) s += '-';
    if (c.plus) s += '+';
    if (c.space) s += ' ';
    if (c.alternate) s += '#';
    if (c.zero) s += '0';
    s += "*.*";
    s += length;
    s += kind;
    return s;
}
template <class T> void print(std::string& out, const Conversion& c, const char* length, char kind, T value) {
    const std::string spec = host_spec(c, length, kind);
    char small[128];
    const int n = std::snprintf(small, sizeof small, spec.c_str(), c.width, c.precision, value);
    if (n < 0) return;
    if (size_t(n) < sizeof small) { out.append(small, size_t(n)); return; }
    const size_t at = out.size();
    out.resize(at + size_t(n) + 1);
    std::snprintf(out.data() + at, size_t(n) + 1, spec.c_str(), c.width, c.precision, value);
    out.resize(at + size_t(n));
}
void pad(std::string& out, const Conversion& c, const char* text, size_t count) {
    const size_t missing = size_t(c.width) > count ? size_t(c.width) - count : 0;
    if (!c.minus) out.append(missing, ' ');
    out.append(text, count);
    if (c.minus) out.append(missing, ' ');
}

}  // namespace

std::string format_guest(uint8_t* base, const char* format, FormatReader& reader) {
    std::string out;
    if (!format) return "(null)";
    for (const char* p = format; *p;) {
        if (*p != '%') { out += *p++; continue; }
        const char* const begin = p++;
        Conversion c;
        if (!read(p, c, reader)) { out.append(begin, p); break; }
        const auto integer = [&](bool sign) -> uint64_t {
            if (c.length == Length::LongLong || (c.length == Length::Long && reader.long_is_64)) return reader.doubleword();
            const uint32_t v = reader.word();
            switch (c.length) {
                case Length::Char: return sign ? uint64_t(int64_t(int8_t(v))) : uint8_t(v);
                case Length::Short: return sign ? uint64_t(int64_t(int16_t(v))) : uint16_t(v);
                default: return sign ? uint64_t(int64_t(int32_t(v))) : v;
            }
        };
        switch (c.kind) {
            case 'd': case 'i': print(out, c, "ll", 'd', static_cast<long long>(integer(true))); break;
            case 'u': case 'o': case 'x': case 'X': print(out, c, "ll", c.kind, static_cast<unsigned long long>(integer(false))); break;
            case 'p': c.precision = 8; print(out, c, "", 'x', static_cast<unsigned>(reader.word())); break;
            case 'c': { const char one = char(reader.word()); pad(out, c, &one, 1); break; }
            case 's': {
                const uint32_t at = reader.word();
                const char* text = at ? reinterpret_cast<const char*>(base + at) : "(null)";
                size_t count = 0;
                while ((c.precision < 0 || count < size_t(c.precision)) && text[count]) ++count;
                pad(out, c, text, count);
                break;
            }
            case 'f': case 'F': case 'e': case 'E': case 'g': case 'G': case 'a': case 'A': print(out, c, "", c.kind, reader.real()); break;
            case 'n': {
                const uint32_t at = reader.word();
                if (!at) break;
                if (c.length == Length::LongLong || (c.length == Length::Long && reader.long_is_64)) to_be<uint64_t>(base + at, out.size());
                else if (c.length == Length::Short) to_be<uint16_t>(base + at, uint16_t(out.size()));
                else if (c.length == Length::Char) base[at] = uint8_t(out.size());
                else to_be<uint32_t>(base + at, uint32_t(out.size()));
                break;
            }
            case '%': out += '%'; break;
            default: out.append(begin, p); break;
        }
    }
    return out;
}

}  // namespace nue::legacy::ppc
