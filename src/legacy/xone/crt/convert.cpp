// Numbers to text and text to numbers.
#include "crt/crt.hpp"

#include <cstdlib>
#include <iterator>
#include <type_traits>

namespace nue::legacy::xone::crt {
namespace {
template <class C> bool blank(C c) { return c == ' ' || (c >= 9 && c <= 13); }
template <class C> int digit(C c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'z' ? c - 'a' + 10 : c >= 'A' && c <= 'Z' ? c - 'A' + 10 : 99; }

template <class T, class C> T parse(X64Context& c, const C* text, const C** end, int base) {
    if (end) *end = text;
    if (!text || (base != 0 && (base < 2 || base > 36))) { invalid_parameter(c, "strtol"); return 0; }
    using U = std::make_unsigned_t<T>;
    const C* p = text;
    while (blank(*p)) ++p;
    bool negative = false;
    if (*p == '-' || *p == '+') negative = *p++ == '-';
    if (base == 0) base = *p != '0' ? 10 : p[1] == 'x' || p[1] == 'X' ? 16 : 8;
    if (base == 16 && *p == '0' && (p[1] == 'x' || p[1] == 'X')) p += 2;
    U v = 0;
    bool any = false, over = false;
    for (int d; (d = digit(*p)) < base; ++p) {
        any = true;
        const U next = U(v * U(base) + U(d));
        if (v > U(~U(0)) / U(base) || next < U(d) || (v == U(~U(0)) / U(base) && U(d) > U(~U(0)) % U(base))) over = true; else v = next;
    }
    if (!any) return 0;
    if (end) *end = p;
    if constexpr (std::is_signed_v<T>) {
        const U limit = U(1) << (sizeof(T) * 8 - 1);
        if (over || (negative ? v > limit : v >= limit)) { error() = ERANGE_; return negative ? T(limit) : T(limit - 1); }
    } else if (over) { error() = ERANGE_; return negative ? T(1) : ~T(0); }     // the limit, with the sign applied to it
    return negative ? T(U(0) - v) : T(v);
}
template <class T, class C> T strto(X64Context& c, const C* text, const C** end, int base) { return parse<T, C>(c, text, end, base); }
// ato*: the digits up to where they end; too large a number stays at the limit.
template <class T, class C> T ato(X64Context& c, const C* text) { return parse<T, C>(c, text, nullptr, 10); }

template <class C> void write(uint64_t v, bool negative, unsigned base, C* out) {
    if (negative) *out++ = '-';
    C* first = out;
    do { const unsigned d = unsigned(v % base); *out++ = C(d < 10 ? '0' + d : 'a' + d - 10); v /= base; } while (v);
    *out-- = 0;
    for (; first < out; ++first, --out) std::swap(*first, *out);
}
template <class T> uint64_t magnitude(T v, int base, bool& negative) {
    negative = std::is_signed_v<T> && base == 10 && int64_t(v) < 0;
    return negative ? 0 - uint64_t(int64_t(v)) : uint64_t(std::make_unsigned_t<T>(v));
}
template <class T, class C> C* itoa_(T v, C* out, int base) { bool n; const uint64_t m = magnitude(v, base, n); write(m, n, unsigned(base), out); return out; }
template <class T, class C> int itoa_s(X64Context& c, T v, C* out, uint64_t size, int base) {
    if (!out || !size) return invalid_parameter(c, "_itoa_s"), EINVAL_;
    out[0] = 0;
    if (base < 2 || base > 36) return invalid_parameter(c, "_itoa_s"), EINVAL_;
    bool negative;
    const uint64_t m = magnitude(v, base, negative);
    C text[72];
    write(m, negative, unsigned(base), text);
    uint64_t n = 0;
    while (text[n]) ++n;
    if (n >= size) return invalid_parameter(c, "_itoa_s", ERANGE_), ERANGE_;
    std::memcpy(out, text, size_t(n + 1) * sizeof(C));
    return 0;
}

double strtod_(X64Context& c, const char* text, const char** end) {
    if (!text) { if (end) *end = nullptr; invalid_parameter(c, "strtod"); return 0; }
    bool range = false;
    const char* stop;
    const double v = parse_double(text, &stop, &range);
    if (end) *end = stop;
    if (range) error() = ERANGE_;
    return v;
}
double atof_(X64Context& c, const char* text) { return strtod_(c, text, nullptr); }
}  // namespace

template <class C> double parse_double(const C* text, const C** end, bool* range) {
    const C* p = text;
    while (blank(*p)) ++p;
    std::string s;
    if (*p == '-' || *p == '+') s += char(*p++);
    bool any = false, nonzero = false;
    for (; *p >= '0' && *p <= '9'; ++p) { any = true; nonzero |= *p != '0'; s += char(*p); }
    if (*p == '.') { s += '.'; ++p; for (; *p >= '0' && *p <= '9'; ++p) { any = true; nonzero |= *p != '0'; s += char(*p); } }
    if (end) *end = any ? p : text;
    if (!any) return 0;
    if (*p == 'e' || *p == 'E' || *p == 'd' || *p == 'D') {
        const C* q = p + 1;
        std::string x = "e";
        if (*q == '-' || *q == '+') x += char(*q++);
        if (*q >= '0' && *q <= '9') { for (; *q >= '0' && *q <= '9'; ++q) x += char(*q); s += x; if (end) *end = q; }
    }
    const double v = std::strtod(s.c_str(), nullptr);
    if (range) *range = nonzero && (v == 0 || v > 1.7976931348623157e308 || v < -1.7976931348623157e308);
    return v;
}
template double parse_double<char>(const char*, const char**, bool*);
template double parse_double<char16_t>(const char16_t*, const char16_t**, bool*);

namespace {
#define AS(name, ...) Export{name, 0, [] { return host<&__VA_ARGS__>("msvcr110.dll!" name); }, Status::Done, ""}
const Export kExports[] = {
    AS("strtol", strto<int32_t, char>), AS("strtoul", strto<uint32_t, char>), AS("_strtoi64", strto<int64_t, char>), AS("_strtoui64", strto<uint64_t, char>),
    AS("wcstol", strto<int32_t, char16_t>), AS("wcstoul", strto<uint32_t, char16_t>), AS("_wcstoi64", strto<int64_t, char16_t>), AS("_wcstoui64", strto<uint64_t, char16_t>),
    AS("atoi", ato<int32_t, char>), AS("atol", ato<int32_t, char>), AS("_atoi64", ato<int64_t, char>), AS("_wtoi", ato<int32_t, char16_t>), AS("_wtol", ato<int32_t, char16_t>), AS("_wtoi64", ato<int64_t, char16_t>),
    AS("_itoa", itoa_<int32_t, char>), AS("_ltoa", itoa_<int32_t, char>), AS("_ultoa", itoa_<uint32_t, char>), AS("_i64toa", itoa_<int64_t, char>), AS("_ui64toa", itoa_<uint64_t, char>), AS("_itow", itoa_<int32_t, char16_t>),
    AS("_itoa_s", itoa_s<int32_t, char>), AS("_ltoa_s", itoa_s<int32_t, char>), AS("_ultoa_s", itoa_s<uint32_t, char>), AS("_i64toa_s", itoa_s<int64_t, char>), AS("_ui64toa_s", itoa_s<uint64_t, char>),
    AS("_itow_s", itoa_s<int32_t, char16_t>), AS("_ultow_s", itoa_s<uint32_t, char16_t>), AS("_i64tow_s", itoa_s<int64_t, char16_t>), AS("_ui64tow_s", itoa_s<uint64_t, char16_t>),
    AS("strtod", strtod_), AS("atof", atof_),
};
}  // namespace
void add_convert() { add_library(kLibrary, kExports, std::size(kExports)); }

}  // namespace nue::legacy::xone::crt
