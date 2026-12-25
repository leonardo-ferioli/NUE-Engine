// printf and its family, as Visual C++ 2012 writes: exponents of three digits, 17 significant digits and then zeros, 1.#INF, %S for the other width, I64.
#include "crt/crt.hpp"

#include <cstdio>
#include <cstdlib>
#include <iterator>
#include <vector>

namespace nue::legacy::xone::crt {
namespace {

template <class C> struct Sink {
    C* out; uint64_t capacity, total = 0;
    void put(C c) { if (total < capacity) out[total] = c; ++total; }
    void fill(char c, int64_t n) { for (; n > 0; --n) put(C(uint8_t(c))); }
};
struct Digits { char text[24]; int count, point; bool negative; };      // 0.text * 10^point

Digits digits_of(double v) {
    Digits d{};
    uint64_t bits;
    std::memcpy(&bits, &v, 8);
    d.negative = bits >> 63;
    if ((bits >> 52 & 0x7FF) == 0x7FF) {
        const uint64_t mantissa = bits & 0xFFFFFFFFFFFFF;
        const char* name = !mantissa ? "1#INF" : !(mantissa >> 51) ? "1#SNAN" : d.negative && mantissa == 1ull << 51 ? "1#IND" : "1#QNAN";
        d.count = int(std::strlen(name)); d.point = 1;
        std::memcpy(d.text, name, size_t(d.count) + 1);
        return d;
    }
    if (!(bits << 1)) { d.text[0] = '0'; d.count = 1; d.point = 0; return d; }
    char t[40];
    std::snprintf(t, sizeof t, "%.16e", v < 0 ? -v : v);
    d.text[0] = t[0];
    std::memcpy(d.text + 1, t + 2, 16);
    d.count = 17; d.point = std::atoi(t + 19) + 1;
    return d;
}
// Keeps `keep` digits, rounding halves up; the marks of infinity and NaN go through it too, as in the original.
std::string rounded(Digits& d, int keep) {
    std::string s(d.text, size_t(d.count));
    if (keep < 0) return {};
    if (keep < int(s.size())) {
        const bool up = s[size_t(keep)] >= '5';
        s.resize(size_t(keep));
        if (up) {
            int i = keep - 1;
            while (i >= 0 && s[size_t(i)] == '9') s[size_t(i--)] = '0';
            if (i >= 0) ++s[size_t(i)];
            else { s.insert(s.begin(), '1'); ++d.point; }                 // one digit more than asked
        }
    } else s.append(size_t(keep) - s.size(), '0');
    return s;
}
std::string exponent(int e, bool upper) {
    char t[12];
    std::snprintf(t, sizeof t, "%c%c%03d", upper ? 'E' : 'e', e < 0 ? '-' : '+', std::abs(e));
    return t;
}
std::string scientific(Digits d, int precision, bool upper, bool point) {
    const bool zero = d.text[0] == '0';
    std::string s = rounded(d, precision + 1);
    std::string r(1, s[0]);
    if (precision || point) r += '.';
    r.append(s, 1, size_t(precision));
    return r + exponent(zero ? 0 : d.point - 1, upper);
}
std::string fixed(Digits d, int precision, bool point) {
    std::string s = d.point + precision >= 0 ? rounded(d, d.point + precision) : std::string();
    std::string r;
    if (d.point > 0) r.assign(s, 0, size_t(d.point)); else r = "0";
    if (precision || point) r += '.';
    if (precision) {
        std::string f = d.point > 0 ? s.substr(size_t(d.point)) : std::string(size_t(std::min(-d.point, precision)), '0') + s;
        f.resize(size_t(precision), '0');
        r += f;
    }
    return r;
}
std::string general(Digits d, int precision, bool upper, bool keep_zeros) {
    if (!precision) precision = 1;
    Digits e = d;
    rounded(e, precision);
    const int x = e.point - 1;
    std::string r = x < -4 || x >= precision ? scientific(d, precision - 1, upper, keep_zeros) : fixed(d, std::max(0, precision - 1 - x), keep_zeros);
    if (!keep_zeros && r.find('.') != std::string::npos) {
        size_t end = r.find(upper ? 'E' : 'e');
        std::string tail = end == std::string::npos ? "" : r.substr(end);
        if (end != std::string::npos) r.resize(end);
        while (r.back() == '0') r.pop_back();
        if (r.back() == '.') r.pop_back();
        r += tail;
    }
    return r;
}
std::string hexadecimal(double v, int precision, bool upper, bool point) {
    uint64_t bits;
    std::memcpy(&bits, &v, 8);
    int e = int(bits >> 52 & 0x7FF);
    uint64_t m = bits & 0xFFFFFFFFFFFFF;
    const char* digits = upper ? "0123456789ABCDEF" : "0123456789abcdef";
    uint64_t lead = e ? 1 : 0;
    e = e ? e - 1023 : m ? -1022 : 0;
    if (precision < 13) {
        const int drop = 4 * (13 - precision);
        uint64_t all = lead << 52 | m;
        all += 7ull << (drop - 4);                              // up when the next digit is more than 8, whatever comes after
        all >>= drop; all <<= drop;
        lead = all >> 52; m = all & 0xFFFFFFFFFFFFF;
    }
    std::string r(1, char('0' + lead));
    if (precision || point) r += '.';
    for (int i = 0; i < precision; ++i) r += i < 13 ? digits[m >> (48 - 4 * i) & 15] : '0';
    char t[12];
    std::snprintf(t, sizeof t, "%c%+d", upper ? 'P' : 'p', e);
    return r + t;
}

}  // namespace

template <class C> int64_t format(C* out, uint64_t capacity, const C* p, VarArgs args, bool* bad) {
    constexpr bool kWide = sizeof(C) == 2;
    Sink<C> sink{out, capacity};
    const auto wrong = [&] { if (bad) *bad = true; return int64_t(-1); };
    while (*p) {
        if (*p != '%') { sink.put(*p++); continue; }
        if (*++p == '%') { sink.put(*p++); continue; }
        bool left = false, plus = false, space = false, alternate = false, zero = false;
        for (;; ++p) {
            if (*p == '-') left = true; else if (*p == '+') plus = true; else if (*p == ' ') space = true; else if (*p == '#') alternate = true; else if (*p == '0') zero = true; else break;
        }
        int width = 0, precision = -1;
        if (*p == '*') { width = args.get<int>(); ++p; if (width < 0) { left = true; width = -width; } }
        else while (*p >= '0' && *p <= '9') width = width * 10 + (*p++ - '0');
        if (*p == '.') {
            precision = 0;
            if (*++p == '*') { precision = args.get<int>(); ++p; if (precision < 0) precision = -1; }
            else while (*p >= '0' && *p <= '9') precision = precision * 10 + (*p++ - '0');
        }
        int bytes = 4;
        bool narrow = false, wide = false;
        for (bool more = true; more;) {
            switch (*p) {
            case 'h': bytes = 2; narrow = true; ++p; break;
            case 'l': if (p[1] == 'l') { bytes = 8; p += 2; } else { wide = true; ++p; } break;
            case 'L': ++p; break;
            case 'w': wide = true; ++p; break;
            case 'I':
                if (p[1] == '6' && p[2] == '4') { bytes = 8; p += 3; }
                else if (p[1] == '3' && p[2] == '2') { bytes = 4; p += 3; }
                else if (p[1] == 'd' || p[1] == 'i' || p[1] == 'o' || p[1] == 'u' || p[1] == 'x' || p[1] == 'X') { bytes = 8; ++p; }
                else return wrong();
                break;
            default: more = false;
            }
        }
        const C type = *p;
        if (!type) return bad ? wrong() : int64_t(sink.total);
        ++p;
        const auto pad = [&](std::string prefix, const std::string& body, bool zeros) {
            const int64_t fill = int64_t(width) - int64_t(prefix.size() + body.size());
            if (!left && !zeros) sink.fill(' ', fill);
            for (char ch : prefix) sink.put(C(uint8_t(ch)));
            if (!left && zeros) sink.fill('0', fill);
            for (char ch : body) sink.put(C(uint8_t(ch)));
            if (left) sink.fill(' ', fill);
        };
        switch (type) {
        case 'c': case 'C': {
            const bool from_wide = type == 'C' ? (kWide ? wide : !narrow) : (kWide ? !narrow : wide);
            const uint32_t v = args.get<uint32_t>();
            if (kWide && from_wide && uint16_t(v) == 0xFFFF) return -1;              // WEOF
            if (!kWide && from_wide && uint16_t(v) > 0xFF) { error() = EILSEQ_; sink.fill(' ', width); break; }        // not in the C locale: nothing is written
            if (!left) sink.fill(zero ? '0' : ' ', width - 1);
            sink.put(C(from_wide ? uint16_t(v) : uint8_t(v)));
            if (left) sink.fill(' ', width - 1);
            break;
        }
        case 's': case 'S': case 'Z': {
            bool from_wide = type == 's' ? (kWide ? !narrow : wide) : (kWide ? wide : !narrow);
            const void* s = args.get<const void*>();
            if (type == 'Z') {                                                      // ANSI_STRING, UNICODE_STRING
                from_wide = wide;
                struct Counted { uint16_t length, maximum; const void* buffer; };
                const auto* counted = static_cast<const Counted*>(s);
                s = counted ? counted->buffer : nullptr;
                if (s) precision = counted->length / (wide ? 2 : 1);
            }
            if (!s) { s = "(null)"; from_wide = false; }
            const auto* a = static_cast<const uint8_t*>(s);
            const auto* w = static_cast<const char16_t*>(s);
            int64_t n = 0;
            while ((precision < 0 || n < precision) && (from_wide ? w[n] != 0 : a[n] != 0)) ++n;
            if (!kWide && from_wide) for (int64_t i = 0; i < n; ++i) if (w[i] > 0xFF) return -1;
            if (!left) sink.fill(zero ? '0' : ' ', width - n);
            for (int64_t i = 0; i < n; ++i) sink.put(C(from_wide ? w[i] : a[i]));
            if (left) sink.fill(' ', width - n);
            break;
        }
        case 'd': case 'i': case 'u': case 'o': case 'x': case 'X': case 'p': {
            uint64_t v = args.get<uint64_t>();
            const bool is_signed = type == 'd' || type == 'i';
            if (type == 'p') { bytes = 8; precision = 16; }
            bool negative = false;
            if (bytes == 2) v = is_signed ? uint64_t(int64_t(int16_t(v))) : uint16_t(v);
            if (bytes == 4) v = is_signed ? uint64_t(int64_t(int32_t(v))) : uint32_t(v);
            if (is_signed && int64_t(v) < 0) { negative = true; v = 0 - v; }
            const unsigned base = type == 'o' ? 8 : type == 'x' || type == 'X' || type == 'p' ? 16 : 10;
            const char* digits = type == 'x' ? "0123456789abcdef" : "0123456789ABCDEF";
            std::string body;
            for (uint64_t r = v; r; r /= base) body.insert(body.begin(), digits[r % base]);
            if (precision < 0) precision = 1; else zero = false;
            if (int(body.size()) < precision) body.insert(0, size_t(precision) - body.size(), '0');
            std::string prefix = is_signed ? (negative ? "-" : plus ? "+" : space ? " " : "") : "";
            if (alternate && base == 8 && (body.empty() || body[0] != '0')) body.insert(body.begin(), '0');
            if (alternate && base == 16 && v) prefix = type == 'x' ? "0x" : "0X";
            pad(prefix, body, zero);
            break;
        }
        case 'e': case 'E': case 'f': case 'g': case 'G': case 'a': case 'A': {
            const double v = args.get<double>();
            const bool upper = type < 'a', hex = type == 'a' || type == 'A';
            const Digits d = digits_of(v);
            if (precision < 0) precision = 6;
            if (hex) {
                const bool number = !(d.count > 1 && d.text[1] == '#');
                std::string body = number ? hexadecimal(v, precision, upper, alternate) : scientific(d, precision, upper, alternate);
                if (!number) body.replace(body.size() - 5, 5, upper ? "P+0" : "p+0");
                pad(std::string(d.negative ? "-" : plus ? "+" : space ? " " : "") + (upper ? "0X" : "0x"), body, zero);
                break;
            }
            const C lower = C(type | 0x20);
            pad(d.negative ? "-" : plus ? "+" : space ? " " : "",
                lower == 'f' ? fixed(d, precision, alternate) : lower == 'g' ? general(d, precision, upper, alternate) : scientific(d, precision, upper, alternate), zero);
            break;
        }
        default: return wrong();                                                    // %n is off by default, and stops too
        }
    }
    return int64_t(sink.total);
}
template int64_t format<char>(char*, uint64_t, const char*, VarArgs, bool*);
template int64_t format<char16_t>(char16_t*, uint64_t, const char16_t*, VarArgs, bool*);

namespace {

// The three rules: no limit; a limit without promise of a terminator (_snprintf); the safe ones.
template <class C> int unlimited(X64Context& c, C* out, const C* text, VarArgs args) {
    bool bad = false;
    const int64_t n = out && text ? format<C>(out, ~0ull >> 1, text, args, &bad) : (bad = true, -1);
    if (bad) return invalid_parameter(c, "sprintf"), -1;
    if (n >= 0) out[n] = 0;
    return int(n);
}
template <class C> int limited(X64Context& c, C* out, uint64_t count, const C* text, VarArgs args) {
    bool bad = !text || (count && !out);
    const int64_t n = bad ? -1 : format<C>(out, count, text, args, &bad);
    if (bad) return invalid_parameter(c, "_snprintf"), -1;
    if (n >= 0 && uint64_t(n) < count) out[n] = 0; else if (n >= 0 && out) error() = ERANGE_;
    return n < 0 || (uint64_t(n) > count && out) ? -1 : int(n);
}
template <class C> int safe(X64Context& c, C* out, uint64_t size, uint64_t count, const C* text, VarArgs args) {
    if (!text) return invalid_parameter(c, "sprintf_s"), -1;
    if (!out && !size && !count) return 0;
    if (!out || !size) return invalid_parameter(c, "sprintf_s"), -1;
    bool bad = false;
    const uint64_t room = std::min(size - 1, count);
    const int64_t n = format<C>(out, room, text, args, &bad);
    if (bad || n < 0) { out[0] = 0; if (bad) invalid_parameter(c, "sprintf_s"); return -1; }
    if (uint64_t(n) <= room) { out[n] = 0; return int(n); }
    if (count == kTruncate || count < size) { out[room] = 0; return -1; }
    out[0] = out[room] = 0;
    invalid_parameter(c, "sprintf_s", ERANGE_);
    return -1;
}

template <class C> int sprintf_(X64Context& c, C* out, const C* text) { return unlimited(c, out, text, VarArgs(c, 2)); }
template <class C> int snprintf_(X64Context& c, C* out, uint64_t count, const C* text) { return limited(c, out, count, text, VarArgs(c, 3)); }
template <class C> int vsnprintf_(X64Context& c, C* out, uint64_t count, const C* text, const void* list) { return limited(c, out, count, text, VarArgs(list)); }
template <class C> int sprintf_s_(X64Context& c, C* out, uint64_t size, const C* text) { return safe(c, out, size, ~0ull - 1, text, VarArgs(c, 3)); }
template <class C> int vsprintf_s_(X64Context& c, C* out, uint64_t size, const C* text, const void* list) { return safe(c, out, size, ~0ull - 1, text, VarArgs(list)); }
template <class C> int snprintf_s_(X64Context& c, C* out, uint64_t size, uint64_t count, const C* text) { return safe(c, out, size, count, text, VarArgs(c, 4)); }
template <class C> int vsnprintf_s_(X64Context& c, C* out, uint64_t size, uint64_t count, const C* text, const void* list) { return safe(c, out, size, count, text, VarArgs(list)); }
int vswprintf_c_l(X64Context& c, char16_t* out, uint64_t size, const char16_t* text, const void*, const void* list) {
    if (!text || !out || !size) return invalid_parameter(c, "_vswprintf_c_l"), -1;
    bool bad = false;
    const int64_t n = format<char16_t>(out, size - 1, text, VarArgs(list), &bad);
    if (bad) return invalid_parameter(c, "_vswprintf_c_l"), -1;
    out[n < 0 ? 0 : std::min<uint64_t>(uint64_t(n), size - 1)] = 0;
    return n < 0 || uint64_t(n) >= size ? -1 : int(n);
}

const Export kExports[] = {
    NUE_CRT_AS("sprintf", sprintf_<char>, Done, ""), NUE_CRT_AS("_snprintf", snprintf_<char>, Done, ""), NUE_CRT_AS("_snwprintf", snprintf_<char16_t>, Done, ""),
    NUE_CRT_AS("_vsnprintf", vsnprintf_<char>, Done, ""), NUE_CRT_AS("_vsnwprintf", vsnprintf_<char16_t>, Done, ""),
    NUE_CRT_AS("sprintf_s", sprintf_s_<char>, Done, ""), NUE_CRT_AS("swprintf_s", sprintf_s_<char16_t>, Done, ""),
    NUE_CRT_AS("vsprintf_s", vsprintf_s_<char>, Done, ""), NUE_CRT_AS("vswprintf_s", vsprintf_s_<char16_t>, Done, ""),
    NUE_CRT_AS("_snprintf_s", snprintf_s_<char>, Done, ""), NUE_CRT_AS("_snwprintf_s", snprintf_s_<char16_t>, Done, ""),
    NUE_CRT_AS("_vsnprintf_s", vsnprintf_s_<char>, Done, ""), NUE_CRT_AS("_vsnwprintf_s", vsnprintf_s_<char16_t>, Done, ""),
    NUE_CRT_AS("_vswprintf_c_l", vswprintf_c_l, Done, "the locale is not used: always \"C\""),
};
}  // namespace
void add_format() { add_library(kLibrary, kExports, std::size(kExports)); }

}  // namespace nue::legacy::xone::crt
