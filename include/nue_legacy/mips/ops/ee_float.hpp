// The PlayStation 2's floating point: singles that are not IEEE. Plain functions on bit patterns, without contexts: generated code for coprocessor 1, macro mode (ops/vu0.hpp), the vector units (ps2/vu) and the
// interpreter all calculate with them.
//
//   mul(a, b).bits                                         one product; .events says what happened on the way
//   mul_lanes(s.u32, t.u32)                                four at once, for a vector unit
//   ctx.f[2].u32 = mul_s(ctx.fcr31, a, b);                 mul.s: the same, with the flags of coprocessor 1
//
// The numbers. There is no NaN and no infinity: exponent 255 is an exponent like the others, and the largest number is 0x7FFFFFFF. Exponent 0 is zero, whatever the fraction says. What is too large becomes the
// largest number with its sign.
//
// The operations are cut off rather than rounded, each in the way its circuit is built, and those are not the same as rounding towards zero:
//   sums         the smaller operand is moved into place with one bit more than the result has, the rest of it is gone before the sum is made. A sum that comes out too small for an exponent keeps the fraction it
//                would have had, with exponent 0: whoever calculates with it reads zero, but the bits are there to be seen
//   products     the multiplier leaves out part of the lowest columns, so a carry can be missing: some products are one less in the last place, and a * b is not always b * a (lost_carry below)
//   quotients    found digit by digit without a correction at the end: the result is one of the two neighbours of the exact value, often the nearer one but not always (digits below). Roots too
//   madd, msub   a product as above, then a sum as above. A product that is too large decides the result by itself, and so does an accumulator whose last instruction went over (acc_over, vacc_over)
//
// Everything is made with whole numbers, so the bits are the same on every host and in any rounding mode; the one conversion to float has nothing to round. The loops over lanes have no jumps inside but the one
// that says it is unlikely: compilers make vectors of them.
//
// Where it comes from: the console's answers in ps2autotests (tests/cpu/ee_fpu, tests/vu; ISC, commit 97469ffb), all of which these functions give (tests/legacy/mips/test_ee_float*.cpp). The way the multiplier and
// the divider are wired was read in TellowKrinkle/PS2Float (commit 278e1580, no licence: nothing copied, written again here from the description of the circuits; the divider is the one of Prabhu and Zyner, "167 MHz
// radix-8 divide and square root using overlapped radix-2 stages", ARITH-12, 1995). Sums that are too small, the flags of a lost product and the accumulator's memory: measured on a console by its owner and
// reported in the discussion of PCSX2's pull request 12001 (GPL-3.0+ project: numbers only, nothing copied).
#pragma once

#include "nue_legacy/mips/registers.hpp"

#include <bit>
#include <cstdint>

namespace nue::legacy::mips::ops::ee_float {

inline constexpr uint32_t kSign = 0x80000000u, kLargest = 0x7FFFFFFFu, kFraction = 0x007FFFFFu, kLeadingOne = 0x00800000u, kOne = 0x3F800000u;
constexpr uint32_t exponent(uint32_t v) { return v >> 23 & 255; }
constexpr uint32_t mantissa(uint32_t v) { return (v & kFraction) | kLeadingOne; }

// What an operation has to say beside its result. The values are places in the flag registers of the vector units: the first two in status, the next two in MAC, for lane w.
enum Event : uint32_t {
    kInvalid = 0x10,                                             // 0 / 0, the root of a negative number
    kDivisionByZero = 0x20,
    kUnderflow = 0x100,
    kOverflow = 0x1000,
    kProductUnderflow = 0x10000                                  // the product inside a madd was too small: only the flags that stay hear of it
};
struct Result { uint32_t bits = 0, events = 0; };
template <unsigned N> struct Results { uint32_t bits[N], events[N]; };

// ---------------------------------------------------------------------------------------------------- sums
inline Result add(uint32_t a, uint32_t b) {
    const bool swapped = (a & kLargest) < (b & kLargest);
    const uint32_t x = swapped ? b : a, y = swapped ? a : b;                          // x: the one further from zero
    const uint32_t distance = exponent(x) - exponent(y), places = distance < 31 ? distance : 31;
    const uint32_t greater = mantissa(x) << 1, less = (mantissa(y) << 1) >> places;
    const uint32_t sum = (x ^ y) & kSign ? greater - less : greater + less;
    // 26 bits at most. Without those below the first 24 it goes into a float as it is, and comes out with its leading one found.
    const uint32_t kept = sum & ~(sum >> 24 | sum >> 25);
    const uint32_t scaled = std::bit_cast<uint32_t>(float(int32_t(kept)));
    const int32_t power = int32_t(exponent(scaled) + exponent(x)) - (127 + 24);
    const uint32_t sign = x & kSign, fraction = scaled & kFraction;
    uint32_t bits = sign | uint32_t(power) << 23 | fraction, events = 0;
    if (power > 255) { bits = sign | kLargest; events = kOverflow; }
    if (power < 1) { bits = sign | fraction; events = kUnderflow; }
    if (sum == 0) { bits = 0; events = 0; }
    if (exponent(y) == 0) { bits = exponent(x) ? x : x & y & kSign; events = 0; }      // zero and zero: negative when both are
    return {bits, events};
}
inline Result sub(uint32_t a, uint32_t b) { return add(a, b ^ kSign); }

template <unsigned N> inline Results<N> add_lanes(const uint32_t (&a)[N], const uint32_t (&b)[N]) {
    Results<N> r;
    for (unsigned i = 0; i < N; ++i) {
        const Result one = add(a[i], b[i]);
        r.bits[i] = one.bits;
        r.events[i] = one.events;
    }
    return r;
}
template <unsigned N> inline Results<N> sub_lanes(const uint32_t (&a)[N], const uint32_t (&b)[N]) {
    Results<N> r;
    for (unsigned i = 0; i < N; ++i) {
        const Result one = add(a[i], b[i] ^ kSign);
        r.bits[i] = one.bits;
        r.events[i] = one.events;
    }
    return r;
}

// ---------------------------------------------------------------------------------------------------- products
namespace detail {
struct Halves { uint32_t sum, carry; };                          // a number as the sum of two
inline Halves reduce(uint32_t a, uint32_t b, uint32_t c) { return {a ^ b ^ c, ((a & b) | (c & (a | b))) << 1}; }          // three numbers as the sum of two, without a carry that runs
}  // namespace detail

// 1 when the multiplier's sum lacks a carry into column 15 of the 48, 0 otherwise. a and b are mantissas, `product` the low half of the exact product.
//
// The lower part of the multiplier adds eight rows, one for each two bits of b from the lowest on (Booth's recoding: the row is a times -2, -1, 0, 1 or 2). A negative row is the complement of the positive one, and
// needs a one in its lowest column to be right. The rows go through four levels of adders that make two numbers of three. What lies below column 15 of the two numbers at the end is thrown away, and on the way:
//   - the ones that rows 0 to 4 need are never added;
//   - the first level leaves out columns 8 to 10 of row 4, and 10 and 11 of row 5. The two of row 5 come in beside the next numbers where a place is free, those of row 4 never;
//   - the one of row 7 is added at the very end.
[[gnu::noinline]] inline uint32_t lost_carry(uint32_t a, uint32_t b, uint32_t product) {
    using detail::Halves, detail::reduce;
    uint32_t row[8], one[8];
    for (unsigned k = 0; k < 8; ++k) {
        const uint32_t three = b << 1 >> 2 * k & 7;                                   // bits 2k + 1, 2k and 2k - 1 of b, worth -2, 1 and 1
        const int32_t digit = int32_t(three & 1) + int32_t(three >> 1 & 1) - 2 * int32_t(three >> 2);
        const uint32_t size = digit < 0 ? uint32_t(-digit) * a : uint32_t(digit) * a;
        row[k] = (digit < 0 ? ~size : size) << 2 * k;
        one[k] = digit < 0 ? 1u << 2 * k : 0u;
    }
    const Halves low = reduce(row[1], row[2], row[3]);
    Halves high = reduce(row[4] & ~0x7FFu, row[5] & ~0xFFFu, row[6]);
    high.carry |= one[6] | (row[5] & 0x800u);
    const uint32_t last = row[7] | ((row[5] & 0x400u) + one[5]);
    const Halves second_low = reduce(row[0], low.sum, low.carry), second_high = reduce(last, high.sum, high.carry);
    const Halves third = reduce(second_low.carry, second_high.sum, second_high.carry);
    const Halves fourth = reduce(second_low.sum, third.sum, third.carry);
    return (fourth.sum ^ (fourth.carry + one[7]) ^ product) >> 15 & 1;
}

template <unsigned N> inline Results<N> mul_lanes(const uint32_t (&a)[N], const uint32_t (&b)[N]) {
    uint64_t product[N];
    // A one less in column 15 is only seen in the result when the seven columns between them are all zero.
    bool close = false;
    for (unsigned i = 0; i < N; ++i) {
        product[i] = uint64_t(mantissa(a[i])) * mantissa(b[i]);
        close |= (product[i] & 0x7F8000u) == 0;
    }
    if (close) [[unlikely]] for (unsigned i = 0; i < N; ++i) product[i] -= uint64_t(lost_carry(mantissa(a[i]), mantissa(b[i]), uint32_t(product[i]))) << 15;
    Results<N> r;
    for (unsigned i = 0; i < N; ++i) {
        const uint32_t two = uint32_t(product[i] >> 47), fraction = uint32_t(product[i] >> 23) >> two & kFraction;           // two: the product is 2 or more
        const int32_t power = int32_t(exponent(a[i]) + exponent(b[i]) + two) - 127;
        const uint32_t sign = (a[i] ^ b[i]) & kSign;
        uint32_t bits = sign | uint32_t(power) << 23 | fraction, events = 0;
        if (power > 255) { bits = sign | kLargest; events = kOverflow; }
        if (power < 1) { bits = sign; events = kUnderflow; }
        if (exponent(a[i]) == 0 || exponent(b[i]) == 0) { bits = sign; events = 0; }
        r.bits[i] = bits;
        r.events[i] = events;
    }
    return r;
}

// acc + a * b, and acc - a * b with minus = kSign. `over`: the accumulator's last instruction went over the largest number, one bit for each lane, the first lane highest.
template <unsigned N> inline Results<N> madd_lanes(const uint32_t (&acc)[N], uint32_t over, const uint32_t (&a)[N], const uint32_t (&b)[N], uint32_t minus = 0) {
    const Results<N> products = mul_lanes<N>(a, b);
    Results<N> r;
    for (unsigned i = 0; i < N; ++i) {
        const uint32_t product = products.bits[i] ^ minus;
        const Result sum = add(acc[i], product);
        uint32_t bits = sum.bits, events = sum.events;
        if (over >> (N - 1 - i) & 1) { bits = acc[i]; events = kOverflow; }
        if (products.events[i] & kOverflow) { bits = product; events = kOverflow; }
        if (products.events[i] & kUnderflow) events |= kProductUnderflow;
        r.bits[i] = bits;
        r.events[i] = events;
    }
    return r;
}

inline Result mul(uint32_t a, uint32_t b) {
    const uint32_t x[1] = {a}, y[1] = {b};
    const Results<1> r = mul_lanes<1>(x, y);
    return {r.bits[0], r.events[0]};
}
inline Result madd(uint32_t acc, bool over, uint32_t a, uint32_t b, uint32_t minus = 0) {
    const uint32_t s[1] = {acc}, x[1] = {a}, y[1] = {b};
    const Results<1> r = madd_lanes<1>(s, over, x, y, minus);
    return {r.bits[0], r.events[0]};
}
inline Result msub(uint32_t acc, bool over, uint32_t a, uint32_t b) { return madd(acc, over, a, b, kSign); }

// ---------------------------------------------------------------------------------------------------- quotients and roots
namespace detail {
// The next digit of the result: 1, 0 or -1. The divider does not wait until the two halves of the remainder are added: it adds their eight upper bits, and takes a one in place 23 of either for a one of the sum.
inline int next_digit(Halves remainder) {
    const int whole = int8_t(uint8_t((remainder.sum >> 24) + (remainder.carry >> 24)));
    if (whole > 0 || (whole == 0 && ((remainder.sum | remainder.carry) >> 23 & 1))) return 1;
    return whole < -1 ? -1 : 0;
}
// 25 digits, each one a guess that the next ones make good; the last one stays a guess. multiple(found, one, digit) is what a digit of size `one` takes from the remainder, when `found` was found before it.
template <class Multiple> inline uint32_t digits(uint32_t number, Multiple multiple) {
    Halves remainder = {number, 0};
    uint32_t found = 0;
    int digit = 1;                                                                   // the first one: both numbers begin with a one
    for (int place = 24; place >= 0; --place) {
        const uint32_t one = 1u << place, taken = multiple(found, one, digit);
        found += digit > 0 ? one : digit < 0 ? 0u - one : 0u;
        // To take away is to add the complement and a one, for which the lowest place of the carry is always free.
        const uint32_t row = digit > 0 ? ~taken : digit < 0 ? taken : 0u;
        const Halves left = reduce(remainder.sum, remainder.carry | (digit > 0 ? 1u : 0u), row);
        digit = next_digit(digit ? left : remainder);
        remainder = {left.sum << 1, left.carry << 1};
    }
    return found;
}
[[gnu::noinline]] inline uint32_t quotient(uint32_t a, uint32_t b) {                 // of two mantissas, 2^24 for 1
    const uint32_t divisor = b << 2;
    return digits(a << 2, [divisor](uint32_t, uint32_t, int) { return divisor; });
}
[[gnu::noinline]] inline uint32_t root(uint32_t scaled) {                            // of a mantissa moved left by 1, or by 2 for twice as much; 2^24 for 1
    return digits(scaled, [](uint32_t found, uint32_t one, int digit) { return 2 * found + (digit > 0 ? one : 0u - one); });
}
}  // namespace detail

// Too large and too small say nothing in the flags here.
inline Result div(uint32_t a, uint32_t b) {
    const uint32_t sign = (a ^ b) & kSign;
    if (exponent(b) == 0) return {sign | kLargest, exponent(a) ? kDivisionByZero : kInvalid};
    if (exponent(a) == 0) return {sign, 0};
    const uint32_t q = detail::quotient(mantissa(a), mantissa(b)), whole = q >> 24;   // 0 when a's mantissa is the smaller one
    const int32_t power = int32_t(exponent(a) + whole) - int32_t(exponent(b)) + 126;
    if (power > 255) return {sign | kLargest, 0};
    if (power < 1) return {sign, 0};
    return {sign | uint32_t(power) << 23 | (q >> whole & kFraction), 0};
}
// The root of the number without its sign. A negative one, -0 too, is reported.
inline Result sqrt(uint32_t v) {
    const uint32_t events = v & kSign ? kInvalid : 0u;
    if (exponent(v) == 0) return {0, events};
    const uint32_t odd = exponent(v) & 1, r = detail::root(mantissa(v) << (2 - odd));
    return {(exponent(v) + 127) >> 1 << 23 | (r >> 1 & kFraction), events};
}
// a / sqrt(|b|): both of the above, one after the other
inline Result rsqrt(uint32_t a, uint32_t b) {
    const Result r = sqrt(b), q = div(a, r.bits);
    return {q.bits, q.events | r.events};
}

// ---------------------------------------------------------------------------------------------------- order
// Comparisons look at the number: everything with exponent 0 is the same zero. maximum and minimum look at the bits: a small number is one there, and -0 comes before 0.
constexpr int32_t value_order(uint32_t v) { return exponent(v) == 0 ? 0 : v & kSign ? -int32_t(v & kLargest) : int32_t(v); }
constexpr int32_t bit_order(uint32_t v) { return int32_t(v & kSign ? v ^ kLargest : v); }
constexpr bool equal(uint32_t a, uint32_t b) { return value_order(a) == value_order(b); }
constexpr bool less(uint32_t a, uint32_t b) { return value_order(a) < value_order(b); }
constexpr bool less_or_equal(uint32_t a, uint32_t b) { return value_order(a) <= value_order(b); }
constexpr uint32_t maximum(uint32_t a, uint32_t b) { return bit_order(a) > bit_order(b) ? a : b; }
constexpr uint32_t minimum(uint32_t a, uint32_t b) { return bit_order(a) < bit_order(b) ? a : b; }

// ---------------------------------------------------------------------------------------------------- conversions
// v * 2^Places as a whole number, without what is behind the point; out of range, the end of the range.
template <unsigned Places> constexpr uint32_t to_int(uint32_t v) {
    if (exponent(v) == 0) return 0;
    const int32_t power = int32_t(exponent(v) + Places) - 127;
    if (power < 0) return 0;
    if (power > 30) return v & kSign ? 0x80000000u : 0x7FFFFFFFu;
    const uint32_t size = power > 23 ? mantissa(v) << (power - 23) : mantissa(v) >> (23 - power);
    return v & kSign ? 0u - size : size;
}
// A whole number / 2^Places, cut off after 24 bits
template <unsigned Places> constexpr uint32_t from_int(uint32_t v) {
    if (v == 0) return 0;
    const uint32_t size = v & kSign ? 0u - v : v;
    const unsigned above = unsigned(std::countl_zero(size));
    return (v & kSign) | (127 + 31 - above - Places) << 23 | (size << above >> 8 & kFraction);
}

// ---------------------------------------------------------------------------------------------------- coprocessor 1: the same with fcr31, as the instructions leave it
// Cause bits: invalid 17, division by zero 16, overflow 15, underflow 14: of the last instruction that has something to say about them. Bits 6 to 3 are the same four once more, and stay until ctc1 clears them.
inline constexpr uint32_t kCondition = 0x00800000u, kWritable = 0x0083C078u, kAlwaysSet = 0x01000001u, kRevision = 0x00002E30u, kSumCauses = 0x0000C000u, kDivisionCauses = 0x00030000u;

inline uint32_t control(uint32_t fcr31, unsigned reg) { return reg < 16 ? kRevision : fcr31 | kAlwaysSet; }                       // cfc1: only two registers exist, each sixteen times

inline uint32_t note(uint32_t& fcr31, const Result& r) {
    const uint32_t over = r.events >> 12 & 1, under = r.events >> 8 & 1, lost = r.events >> 16 & 1;
    fcr31 = (fcr31 & ~kSumCauses) | over << 15 | under << 14 | over << 4 | (under | lost) << 3;
    return r.bits;
}
inline uint32_t note_division(uint32_t& fcr31, const Result& r) {
    const uint32_t invalid = r.events >> 4 & 1, by_zero = r.events >> 5 & 1;
    fcr31 = (fcr31 & ~kDivisionCauses) | invalid << 17 | by_zero << 16 | invalid << 6 | by_zero << 5;
    return r.bits;
}
inline uint32_t note_acc(uint32_t& fcr31, uint8_t& over, const Result& r) {
    over = uint8_t(r.events >> 12 & 1);
    return note(fcr31, r);
}
// Instructions that cannot go wrong clear the causes of the sums.
inline uint32_t cleared(uint32_t& fcr31, uint32_t bits) {
    fcr31 &= ~kSumCauses;
    return bits;
}

inline uint32_t add_s(uint32_t& fcr31, uint32_t a, uint32_t b) { return note(fcr31, add(a, b)); }
inline uint32_t sub_s(uint32_t& fcr31, uint32_t a, uint32_t b) { return note(fcr31, sub(a, b)); }
inline uint32_t mul_s(uint32_t& fcr31, uint32_t a, uint32_t b) { return note(fcr31, mul(a, b)); }
inline uint32_t madd_s(uint32_t& fcr31, uint32_t acc, uint8_t over, uint32_t a, uint32_t b) { return note(fcr31, madd(acc, over != 0, a, b)); }
inline uint32_t msub_s(uint32_t& fcr31, uint32_t acc, uint8_t over, uint32_t a, uint32_t b) { return note(fcr31, msub(acc, over != 0, a, b)); }
// To the accumulator: the text assigns ctx.acc.u32
inline uint32_t adda_s(uint32_t& fcr31, uint8_t& over, uint32_t a, uint32_t b) { return note_acc(fcr31, over, add(a, b)); }
inline uint32_t suba_s(uint32_t& fcr31, uint8_t& over, uint32_t a, uint32_t b) { return note_acc(fcr31, over, sub(a, b)); }
inline uint32_t mula_s(uint32_t& fcr31, uint8_t& over, uint32_t a, uint32_t b) { return note_acc(fcr31, over, mul(a, b)); }
inline uint32_t madda_s(uint32_t& fcr31, uint32_t acc, uint8_t& over, uint32_t a, uint32_t b) { return note_acc(fcr31, over, madd(acc, over != 0, a, b)); }
inline uint32_t msuba_s(uint32_t& fcr31, uint32_t acc, uint8_t& over, uint32_t a, uint32_t b) { return note_acc(fcr31, over, msub(acc, over != 0, a, b)); }
inline uint32_t div_s(uint32_t& fcr31, uint32_t a, uint32_t b) { return note_division(fcr31, div(a, b)); }
inline uint32_t sqrt_s(uint32_t& fcr31, uint32_t v) { return note_division(fcr31, sqrt(v)); }
inline uint32_t rsqrt_s(uint32_t& fcr31, uint32_t a, uint32_t b) { return note_division(fcr31, rsqrt(a, b)); }
inline uint32_t max_s(uint32_t& fcr31, uint32_t a, uint32_t b) { return cleared(fcr31, maximum(a, b)); }
inline uint32_t min_s(uint32_t& fcr31, uint32_t a, uint32_t b) { return cleared(fcr31, minimum(a, b)); }
inline uint32_t abs_s(uint32_t& fcr31, uint32_t v) { return cleared(fcr31, v & kLargest); }
inline uint32_t neg_s(uint32_t& fcr31, uint32_t v) { return cleared(fcr31, v ^ kSign); }
inline void condition(uint32_t& fcr31, bool holds) { fcr31 = holds ? fcr31 | kCondition : fcr31 & ~kCondition; }                   // c.<condition>.s

// ---------------------------------------------------------------------------------------------------- the vector units: flags, clipping, random numbers
// MAC: four bits for each of overflow, underflow, sign and zero, from bit 15 down; in each four x, y, z, w. This is one lane's share: place 3 is x, 0 is w. Lanes that an instruction does not write have none.
// A result that is too small counts as zero, also when some of its fraction is left.
constexpr uint32_t mac(uint32_t bits, uint32_t events, unsigned place) {
    const uint32_t zero = (bits & kLargest) == 0 || (events & kUnderflow) ? 1u : 0u;
    return ((events & (kOverflow | kUnderflow)) | bits >> 31 << 4 | zero) << place;
}
// Status, bits 0 to 3: zero, sign, underflow, overflow in any lane. 4 and 5: the last division was invalid, or by zero. 6 to 11: the same six once more, and stay until ctc2 clears them.
inline constexpr uint32_t kStatusSums = 0x00F, kStatusDivision = 0x030, kStatusSticky = 0xFC0;
constexpr uint32_t summary(uint32_t mac) { return (mac & 0x000F ? 1u : 0u) | (mac & 0x00F0 ? 2u : 0u) | (mac & 0x0F00 ? 4u : 0u) | (mac & 0xF000 ? 8u : 0u); }
constexpr uint32_t sticky(uint32_t mac, uint32_t events) { return summary(mac) << 6 | (events & kProductUnderflow ? 0x100u : 0u); }
constexpr uint32_t status_after_sum(uint32_t status, uint32_t mac, uint32_t events) { return (status & ~kStatusSums) | summary(mac) | sticky(mac, events); }
constexpr uint32_t status_after_division(uint32_t status, uint32_t events) { return (status & ~kStatusDivision) | (events & kStatusDivision) | (events & kStatusDivision) << 6; }

// CLIP: six bits for each of the last four, the newest lowest: x > |w|, x < -|w|, the same for y, for z.
constexpr uint32_t clip(uint32_t flags, const uint32_t (&v)[4], uint32_t w) {
    const int32_t limit = value_order(w & kLargest);
    uint32_t now = 0;
    for (unsigned i = 0; i < 3; ++i) now |= (value_order(v[i]) > limit ? 1u : 0u) << 2 * i | (value_order(v[i]) < -limit ? 2u : 0u) << 2 * i;
    return (flags << 6 | now) & 0x00FFFFFFu;
}

// R: 23 random bits, kept as the fraction of a number between 1 and 2.
constexpr uint32_t random_from(uint32_t v) { return kOne | (v & kFraction); }                                                         // RINIT, and RXOR with the old value in v
constexpr uint32_t random_next(uint32_t r) { return random_from(r << 1 | ((r >> 4 ^ r >> 22) & 1)); }                                 // RNEXT

}  // namespace nue::legacy::mips::ops::ee_float
