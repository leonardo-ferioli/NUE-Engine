// %f, %e and %g. The library of those years works with 17 digits and rounds halves up; it writes three digits of exponent, and "1.#INF" and "1.#IND" as if they were digits,
// rounding included ("%.2f" of infinity is "1.#J"). A title that compares or parses such a text finds the same one here on every host and in every locale.
#include "rtl/rtl.hpp"

#include <bit>
#include <cmath>
#include <cstdio>

namespace nue::legacy::xbox::system::rtl {
namespace {

struct Decimal {                                                // 0.<digits> x 10^point
    std::string digits;
    int point = 0;
    bool zero = false;
};

Decimal decimal(double value) {
    const uint64_t bits = std::bit_cast<uint64_t>(value), fraction = bits & 0xFFFFFFFFFFFFF;
    if ((bits >> 52 & 0x7FF) == 0x7FF) {
        if (!fraction) return {"1#INF", 1};
        if (bits == 0xFFF8000000000000) return {"1#IND", 1};    // what an invalid operation gives on this processor
        return {fraction >> 51 ? "1#QNAN" : "1#SNAN", 1};
    }
    if (!(bits << 1)) return {"0", 0, true};
    char text[48];
    std::snprintf(text, sizeof text, "%.16e", std::fabs(value));
    Decimal d;
    const char* p = text;
    for (; *p && *p != 'e'; ++p) if (*p >= '0' && *p <= '9') d.digits += *p;        // whatever the host's locale puts between them
    const bool small_value = *p && p[1] == '-';
    int exponent = 0;
    for (; *p; ++p) if (*p >= '0' && *p <= '9') exponent = exponent * 10 + (*p - '0');
    d.point = (small_value ? -exponent : exponent) + 1;
    return d;
}

void round_to(Decimal& d, int count) {                          // `count` digits; less than none leaves nothing
    if (count < 0) { d.digits.clear(); return; }
    if (size_t(count) >= d.digits.size()) return;
    const bool up = d.digits[size_t(count)] >= '5';
    d.digits.resize(size_t(count));
    if (!up) return;
    for (size_t n = d.digits.size(); n-- > 0;) {
        if (d.digits[n] != '9') { ++d.digits[n]; return; }
        d.digits[n] = '0';
    }
    d.digits.insert(d.digits.begin(), '1');
    ++d.point;
}

std::string join(std::string whole, std::string fraction, bool strip, bool point) {
    if (strip) while (!fraction.empty() && fraction.back() == '0') fraction.pop_back();
    if (!fraction.empty() || point) whole += '.';
    return whole + fraction;
}
std::string fixed(Decimal d, int places, bool strip, bool alternate) {
    round_to(d, d.point + places);
    std::string whole = "0", fraction;
    if (d.point > 0) {
        if (d.digits.size() < size_t(d.point)) d.digits.resize(size_t(d.point), '0');
        whole = d.digits.substr(0, size_t(d.point));
        fraction = d.digits.substr(size_t(d.point));
    } else {
        fraction = std::string(size_t(-d.point), '0') + d.digits;
    }
    fraction.resize(size_t(places), '0');
    return join(whole, fraction, strip, alternate);
}
std::string scientific(Decimal d, int places, bool strip, bool alternate, char letter) {
    round_to(d, places + 1);
    d.digits.resize(size_t(places) + 1, '0');
    const int exponent = d.zero ? 0 : d.point - 1;
    std::string digits = std::to_string(exponent < 0 ? -exponent : exponent);
    while (digits.size() < 3) digits.insert(digits.begin(), '0');
    return join(d.digits.substr(0, 1), d.digits.substr(1), strip, alternate) + letter + (exponent < 0 ? '-' : '+') + digits;
}
}  // namespace

std::string float_text(double value, char type, int precision, bool alternate) {
    const Decimal d = decimal(value);
    if (precision < 0) precision = 6;
    if (type == 'f') return fixed(d, precision, false, alternate);
    if (type == 'e' || type == 'E') return scientific(d, precision, false, alternate, type);
    // %g: the shorter of the two, by the exponent that is left after rounding, and without zeros at the end unless they are asked for
    const int digits = precision ? precision : 1;
    Decimal rounded = d;
    round_to(rounded, digits);
    const int exponent = rounded.point - 1;                     // -1 for zero
    if (exponent < -4 || exponent >= digits) return scientific(d, digits - 1, !alternate, alternate, type == 'G' ? 'E' : 'e');
    return fixed(d, digits - 1 - exponent, !alternate, alternate);
}

}  // namespace nue::legacy::xbox::system::rtl
