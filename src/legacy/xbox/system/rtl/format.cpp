// %[flags][width][.precision][h l w I64 I32 ll]type, with the types of Microsoft's library: d i u o x X p, c C s S Z, f e E g G, n.
#include "rtl/format.hpp"

#include "rtl/rtl.hpp"

#include <algorithm>
#include <cmath>
#include <string_view>

namespace nue::legacy::xbox::system {
namespace {

constexpr int kWidest = 65536;                                  // a width that is no width but a wild argument does not take the host's memory

struct Spec {
    bool left = false, plus = false, space = false, alternate = false, zero = false;
    int width = 0, precision = -1;
    enum class Size : uint8_t { Word, Half, Wide, Double } size = Size::Word;
    bool w = false;                                             // `Wide` said with w: only that is for counted strings
};

// Text and numbers alike are filled with zeros when '0' says so; they go between the sign and the rest.
void put(std::string& out, const Spec& s, std::string_view sign, std::string_view body) {
    const size_t length = sign.size() + body.size(), fill = size_t(s.width) > length ? size_t(s.width) - length : 0;
    if (!s.left && !s.zero) out.append(fill, ' ');
    out += sign;
    if (!s.left && s.zero) out.append(fill, '0');
    out += body;
    if (s.left) out.append(fill, ' ');
}
std::string_view sign_of(const Spec& s, bool negative) { return negative ? "-" : s.plus ? "+" : s.space ? " " : ""; }

void put_integer(std::string& out, Spec s, uint64_t value, unsigned base, bool capitals, std::string_view sign) {
    std::string digits;
    for (uint64_t v = value; v; v /= base) digits.insert(digits.begin(), (capitals ? "0123456789ABCDEF" : "0123456789abcdef")[v % base]);
    const size_t least = s.precision < 0 ? 1 : size_t(s.precision);
    if (digits.size() < least) digits.insert(0, least - digits.size(), '0');
    if (s.precision >= 0) s.zero = false;                       // how many digits is said already
    if (s.alternate && base == 8 && (digits.empty() || digits[0] != '0')) digits.insert(digits.begin(), '0');
    if (s.alternate && base == 16 && value) sign = capitals ? "0X" : "0x";
    put(out, s, sign, digits);
}

const char* read_spec(const char* p, VarArgs& arguments, Spec& s) {
    for (;; ++p) {
        if (*p == '-') s.left = true;
        else if (*p == '+') s.plus = true;
        else if (*p == ' ') s.space = true;
        else if (*p == '#') s.alternate = true;
        else if (*p == '0') s.zero = true;
        else break;
    }
    const auto number = [&](int& n) {
        if (*p == '*') { n = arguments.next<int32_t>(); ++p; return; }
        for (n = 0; *p >= '0' && *p <= '9'; ++p) n = std::min(n * 10 + (*p - '0'), kWidest);
    };
    number(s.width);
    if (s.width < 0) { s.left = true; s.width = s.width < -kWidest ? kWidest : -s.width; }
    s.width = std::min(s.width, kWidest);
    if (*p == '.') { ++p; number(s.precision); s.precision = std::clamp(s.precision, -1, kWidest); }
    for (;; ++p) {
        if (p[0] == 'I' && p[1] == '6' && p[2] == '4') { s.size = Spec::Size::Double; p += 2; }
        else if (p[0] == 'I' && p[1] == '3' && p[2] == '2') p += 2;
        else if (p[0] == 'l' && p[1] == 'l') { s.size = Spec::Size::Double; ++p; }
        else if (*p == 'l' || *p == 'w') { s.size = Spec::Size::Wide; s.w = *p == 'w'; }
        else if (*p == 'h') s.size = Spec::Size::Half;
        else return p;
    }
}

// The characters of a text up to its zero or `most`; what lies behind is not looked at.
std::string characters(Kernel& k, uint32_t address, bool wide, size_t most) {
    std::string s;
    if (wide) { for (const uint16_t* u = k.ptr<uint16_t>(address); s.size() < most && *u; ++u) s += char(rtl::to_byte(*u)); }
    else { for (const char* c = k.ptr<char>(address); s.size() < most && *c; ++c) s += *c; }
    return s;
}
}  // namespace

std::string format(Kernel& k, uint32_t text, VarArgs arguments) {
    std::string out;
    if (!text) return out;
    for (const char* p = k.ptr<char>(text); *p;) {
        if (*p != '%') { out += *p++; continue; }
        Spec s;
        p = read_spec(p + 1, arguments, s);
        if (!*p) break;                                         // a '%' at the end says nothing
        const char type = *p++;
        const bool big = s.size == Spec::Size::Double, half = s.size == Spec::Size::Half;
        const bool wide = s.size == Spec::Size::Wide || ((type == 'S' || type == 'C') && !half);
        const size_t most = s.precision < 0 ? size_t(1) << 20 : size_t(s.precision);
        switch (type) {
        case 'd': case 'i': {
            int64_t v = big ? arguments.next<int64_t>() : arguments.next<int32_t>();
            if (half) v = int16_t(v);
            put_integer(out, s, v < 0 ? 0 - uint64_t(v) : uint64_t(v), 10, false, sign_of(s, v < 0));
            break;
        }
        case 'u': case 'o': case 'x': case 'X': {
            uint64_t v = big ? arguments.next<uint64_t>() : arguments.next<uint32_t>();
            if (half) v &= 0xFFFF;
            put_integer(out, s, v, type == 'u' ? 10 : type == 'o' ? 8 : 16, type == 'X', "");
            break;
        }
        case 'p':
            s.precision = 8;
            put_integer(out, s, arguments.next<uint32_t>(), 16, true, "");
            break;
        case 'c': case 'C': {
            const uint32_t v = arguments.next<uint32_t>();
            const char c = char(wide ? rtl::to_byte(uint16_t(v)) : uint8_t(v));
            put(out, s, "", {&c, 1});
            break;
        }
        case 's': case 'S': {
            const uint32_t address = arguments.next<uint32_t>();
            put(out, s, "", address ? characters(k, address, wide, most) : std::string("(null)").substr(0, most));
            break;
        }
        case 'Z': {                                             // a counted string: AnsiString, or UnicodeString with w. It is printed whole, whatever the precision
            const uint32_t address = arguments.next<uint32_t>();
            const AnsiString string = address ? *k.ptr<AnsiString>(address) : AnsiString{};
            std::string body;
            if (!string.Buffer) body = "(null)";
            else if (!s.w) body.assign(k.ptr<char>(string.Buffer), string.Length);
            else for (uint32_t n = 0; n < string.Length / 2u; ++n) body += char(rtl::to_byte(k.ptr<uint16_t>(string.Buffer)[n]));
            put(out, s, "", body);
            break;
        }
        case 'f': case 'e': case 'E': case 'g': case 'G': {
            const double v = arguments.next<double>();
            put(out, s, sign_of(s, std::signbit(v)), rtl::float_text(v, type, s.precision, s.alternate));
            break;
        }
        case 'n': {                                             // how many characters there are so far
            const uint32_t address = arguments.next<uint32_t>();
            if (half) *k.ptr<uint16_t>(address) = uint16_t(out.size());
            else *k.ptr<uint32_t>(address) = uint32_t(out.size());
            break;
        }
        default: out += type; break;                            // '%', and any letter without a meaning
        }
    }
    return out;
}

}  // namespace nue::legacy::xbox::system
