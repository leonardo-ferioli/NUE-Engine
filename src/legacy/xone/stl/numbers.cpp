// Numbers to and from streams: operator<< and operator>>, with the rules of num_put and num_get in the "C" locale (no thousands, a point, "true" and "false").
#include "stl/stl.hpp"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <limits>

namespace nue::legacy::xone::stl {
namespace {
// ---- writing
template <class C> bool put_repeated(X64Context& c, Buffer<C>* b, C ch, int64_t n) { for (; n > 0; --n) if (put(c, b, ch) == Traits<C>::kEnd) return false; return true; }
template <class C> bool put_text(X64Context& c, Buffer<C>* b, const char* from, int64_t n) { for (; n > 0; --n) if (put(c, b, C(uint8_t(*from++))) == Traits<C>::kEnd) return false; return true; }
// The number's text in the stream's width: `prefix` characters (sign, 0x) go before the filling when it is internal.
template <class C> bool put_field(X64Context& c, Ios<C>* i, const std::string& text, int64_t prefix) {
    const int64_t n = int64_t(text.size()), more = std::max<int64_t>(i->width - n, 0);
    const int32_t side = i->flags & (kLeft | kRight | kInternal);
    const int64_t before = side == kLeft ? n : side == kInternal ? prefix : 0;
    const bool good = put_text(c, i->buffer, text.data(), before) && put_repeated(c, i->buffer, i->fill, more) && put_text(c, i->buffer, text.data() + before, n - before);
    i->width = 0;
    return good;
}
std::string print(const char* format, uint64_t first, uint64_t second = 0) {
    const uint64_t values[2] = {first, second};
    const int64_t n = crt::format<char>(nullptr, 0, format, VarArgs(values));
    std::string s(size_t(std::max<int64_t>(n, 0)), '\0');
    crt::format<char>(s.data(), s.size(), format, VarArgs(values));
    return s;
}
int64_t prefix_of(const std::string& text, bool hexadecimal) {
    const size_t sign = !text.empty() && (text[0] == '+' || text[0] == '-');
    return int64_t(hexadecimal && text.size() >= sign + 2 && text[sign] == '0' && (text[sign + 1] | 32) == 'x' ? sign + 2 : sign);
}
template <class C> bool put_integer(X64Context& c, Ios<C>* i, uint64_t value, bool is_signed, bool is_long) {
    const int32_t base = i->flags & (kDecimal | kOctal | kHexadecimal);
    std::string f = "%";
    if (i->flags & kShowPlus) f += '+';
    if (i->flags & kShowBase) f += '#';
    if (is_long) f += "I64";
    f += base == kOctal ? 'o' : base == kHexadecimal ? (i->flags & kUpper ? 'X' : 'x') : is_signed ? 'd' : 'u';
    const std::string text = print(f.c_str(), value);
    return put_field(c, i, text, prefix_of(text, base == kHexadecimal));
}
template <class C> bool put_real(X64Context& c, Ios<C>* i, double value) {
    const int32_t style = i->flags & (kFixed | kScientific);
    const bool upper = (i->flags & kUpper) != 0;
    std::string f = "%";
    if (i->flags & kShowPlus) f += '+';
    if (i->flags & kShowPoint) f += '#';
    f += ".*";
    f += style == kFixed ? 'f' : style == (kFixed | kScientific) ? (upper ? 'A' : 'a') : style == kScientific ? (upper ? 'E' : 'e') : upper ? 'G' : 'g';
    int64_t precision = i->precision <= 0 && !(i->flags & kFixed) ? 6 : i->precision;
    // What the library does itself: zeros after 36 digits, even where %g writes none, and those of a large fixed number, which it divides first.
    constexpr int64_t kMost = 36;
    int64_t zeros = 0, large = 0;
    if (style != kFixed) { zeros = std::max<int64_t>(precision - kMost, 0); precision -= zeros; }
    else if (std::isfinite(value)) for (; std::fabs(value) >= 1e35; large += 10) value /= 1e10;
    uint64_t bits;
    std::memcpy(&bits, &value, 8);
    std::string text = print(f.c_str(), uint64_t(int32_t(precision)), bits);
    const size_t point = text.find('.');
    if (zeros && point != std::string::npos) text.insert(std::min(text.find_first_of(style == (kFixed | kScientific) ? "pP" : "eE"), text.size()), size_t(zeros), '0');
    if (large) text.insert(std::min(point, text.size()), size_t(large), '0');
    return put_field(c, i, text, prefix_of(text, style == (kFixed | kScientific)));
}
template <class C, class T> Stream* insert_integer(X64Context& c, Stream* s, T value) {
    return insert<C>(c, s, [&](Ios<C>* i) {
        // A negative short in octal or hexadecimal is written as 16 bits.
        const uint64_t bits = sizeof(T) == 2 && (i->flags & (kOctal | kHexadecimal)) ? uint16_t(value) : uint64_t(int64_t(value));
        return put_integer(c, i, bits, std::is_signed_v<T>, sizeof(T) == 8);
    });
}
template <class C, class T> Stream* insert_real(X64Context& c, Stream* s, T value) { return insert<C>(c, s, [&](Ios<C>* i) { return put_real(c, i, double(value)); }); }
Stream* insert_bool(X64Context& c, Stream* s, bool value) {
    return insert<char>(c, s, [&](Ios<char>* i) { return i->flags & kAlpha ? put_field(c, i, value ? "true" : "false", 0) : put_integer(c, i, value, true, false); });
}
Stream* insert_manipulator(X64Context& c, Stream* s, uint64_t function) { call_guest<void*>(c, function, base_of(s)); return s; }

// ---- reading: the characters that can be part of the number are taken, then the text is converted
template <class C> struct Source {
    X64Context& c; Buffer<C>* b;
    typename Traits<C>::Int at() { return peek(c, b); }
    bool ended() { return at() == Traits<C>::kEnd; }
    char here() { const auto ch = at(); return ch != Traits<C>::kEnd && uint32_t(ch) < 128 ? char(ch) : '\0'; }
    void skip() { bump(c, b); }
    bool sign(std::string& s) { const char ch = here(); if (ch != '+' && ch != '-') return false; s += ch; skip(); return true; }
    bool digits(std::string& s) { bool any = false; for (char ch; (ch = here()) >= '0' && ch <= '9'; skip()) { s += ch; any = true; } return any; }
};
int digit_of(char ch) { return ch >= '0' && ch <= '9' ? ch - '0' : (ch | 32) >= 'a' && (ch | 32) <= 'f' ? (ch | 32) - 'a' + 10 : 99; }
struct Integer { uint64_t magnitude = 0; bool negative = false, valid = false, too_large = false; };
template <class C> Integer read_integer(Source<C> from, int32_t flags) {
    Integer r;
    const int32_t field = flags & (kDecimal | kOctal | kHexadecimal);
    uint32_t base = field == kOctal ? 8 : field == kHexadecimal ? 16 : field ? 10 : 0;
    std::string sign;
    from.sign(sign);
    r.negative = sign == "-";
    if (from.here() == '0') {
        from.skip();
        r.valid = true;
        if ((from.here() | 32) == 'x' && (!base || base == 16)) { from.skip(); base = 16; r.valid = false; }
        else if (!base) base = 8;
    }
    if (!base) base = 10;
    for (int d; (d = digit_of(from.here())) < int(base); from.skip()) {
        r.valid = true;
        if (r.magnitude > (~0ull - uint64_t(d)) / base) r.too_large = true;
        else r.magnitude = r.magnitude * base + uint64_t(d);
    }
    return r;
}
template <class C> bool read_real(Source<C> from, double& value, bool& range) {
    std::string s;
    from.sign(s);
    bool any = from.digits(s);
    if (from.here() == '.') { s += '.'; from.skip(); any |= from.digits(s); }
    if (any && (from.here() | 32) == 'e') { s += 'e'; from.skip(); from.sign(s); any = from.digits(s); }
    if (!any) return false;
    const char* end = nullptr;
    value = crt::parse_double<char>(s.c_str(), &end, &range);
    return true;
}
template <class C, class F> Stream* extract(X64Context& c, Stream* s, F&& read) {        // `read` gives the state it leaves
    Locked<C> locked(c, s);
    if (!begin_input<C>(c, s, false)) return s;
    Ios<C>* i = ios_of<C>(s);
    Source<C> from{c, i->buffer};
    int32_t state = read(from, i->flags);
    if (from.ended()) state |= kEof;
    set_state(c, i, state);
    return s;
}
template <class C, class T> Stream* extract_integer(X64Context& c, Stream* s, T* out) {
    return extract<C>(c, s, [&](Source<C> from, int32_t flags) {
        const Integer r = read_integer(from, flags);
        if constexpr (std::is_signed_v<T>) {
            const uint64_t limit = uint64_t(std::numeric_limits<T>::max()) + r.negative;
            if (!r.valid || r.too_large || r.magnitude > limit) return int32_t(kFail);
        } else if (!r.valid || r.too_large || r.magnitude > std::numeric_limits<T>::max()) return int32_t(kFail);
        *out = T(r.negative ? 0 - r.magnitude : r.magnitude);
        return 0;
    });
}
template <class C, class T> Stream* extract_real(X64Context& c, Stream* s, T* out) {
    return extract<C>(c, s, [&](Source<C> from, int32_t) {
        double value = 0;
        bool range = false;
        if (!read_real(from, value, range) || range) return int32_t(kFail);
        if (sizeof(T) == 4 && ((std::isinf(T(value)) && !std::isinf(value)) || (T(value) == 0 && value != 0))) return int32_t(kFail);
        *out = T(value);
        return 0;
    });
}

#define OUT_D "??6?$basic_ostream@DU?$char_traits@D@std@@@std@@QEAAAEAV01@"
#define OUT_W "??6?$basic_ostream@_WU?$char_traits@_W@std@@@std@@QEAAAEAV01@"
#define IN_D "??5?$basic_istream@DU?$char_traits@D@std@@@std@@QEAAAEAV01@AEA"
#define IN_W "??5?$basic_istream@_WU?$char_traits@_W@std@@@std@@QEAAAEAV01@AEA"
using D = char; using W = char16_t;
const Export kExports[] = {
    NUE_STL(OUT_D "F@Z", (insert_integer<D, int16_t>)), NUE_STL(OUT_D "G@Z", (insert_integer<D, uint16_t>)), NUE_STL(OUT_D "H@Z", (insert_integer<D, int32_t>)), NUE_STL(OUT_D "I@Z", (insert_integer<D, uint32_t>)),
    NUE_STL(OUT_D "J@Z", (insert_integer<D, int32_t>)), NUE_STL(OUT_D "K@Z", (insert_integer<D, uint32_t>)), NUE_STL(OUT_D "_J@Z", (insert_integer<D, int64_t>)), NUE_STL(OUT_D "_K@Z", (insert_integer<D, uint64_t>)),
    NUE_STL(OUT_D "M@Z", (insert_real<D, float>)), NUE_STL(OUT_D "N@Z", (insert_real<D, double>)), NUE_STL(OUT_D "_N@Z", insert_bool), NUE_STL(OUT_D "P6AAEAVios_base@1@AEAV21@@Z@Z", insert_manipulator),
    NUE_STL(OUT_W "H@Z", (insert_integer<W, int32_t>)), NUE_STL(OUT_W "_K@Z", (insert_integer<W, uint64_t>)), NUE_STL(OUT_W "N@Z", (insert_real<W, double>)),
    NUE_STL(IN_D "F@Z", (extract_integer<D, int16_t>)), NUE_STL(IN_D "G@Z", (extract_integer<D, uint16_t>)), NUE_STL(IN_D "H@Z", (extract_integer<D, int32_t>)), NUE_STL(IN_D "I@Z", (extract_integer<D, uint32_t>)),
    NUE_STL(IN_D "J@Z", (extract_integer<D, int32_t>)), NUE_STL(IN_D "K@Z", (extract_integer<D, uint32_t>)), NUE_STL(IN_D "_J@Z", (extract_integer<D, int64_t>)), NUE_STL(IN_D "_K@Z", (extract_integer<D, uint64_t>)),
    NUE_STL(IN_D "M@Z", (extract_real<D, float>)), NUE_STL(IN_D "N@Z", (extract_real<D, double>)), NUE_STL(IN_W "H@Z", (extract_integer<W, int32_t>)), NUE_STL(IN_W "N@Z", (extract_real<W, double>)),
};
}  // namespace
void add_numbers() { add_library(kLibrary, kExports, std::size(kExports)); }
}  // namespace nue::legacy::xone::stl
