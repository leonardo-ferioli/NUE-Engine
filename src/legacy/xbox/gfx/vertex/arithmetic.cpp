#include "vertex/arithmetic.hpp"

namespace nue::legacy::xbox::gfx::vtx {
namespace {

constexpr float kLeastNormal = 1.17549435e-38f;                     // numbers below it are 0 to the chip
constexpr uint32_t kInfinity = 0x7F800000u;
constexpr int32_t kSign = int32_t(0x80000000u), kExponent = 0x7F800000, kMantissa = 0x007FFFFF, kOne = 0x3F800000;

Val infinity(Val like) { return like.code->bits(kInfinity); }
Val with_sign_of(Val size, Val sign) { return float_of_bits(bits_of(size) | (bits_of(sign) & sign.code->integer(kSign))); }

// Integers in the order of the floats they come from.
Int ordered(Val a) {
    const Int b = bits_of(a);
    return b ^ (shift_right(b, 31) & a.code->integer(0x7FFFFFFF, a.size));
}

}  // namespace

Val times(Val a, Val b) {
    if (a.size < b.size) a = spread(a, b.size);
    if (b.size < a.size) b = spread(b, a.size);
    return select((a == 0.0f) | (b == 0.0f), a.code->number(0, a.size), a * b);
}

Val unit(Val v) {
    const Val square = dot(v, v);
    return select(square > 0.0f, v * inverse_root(square), v.code->number(0, v.size));
}

Val dot_product(Val a, Val b, uint32_t terms, bool plus_w) {
    const Val products = times(a, b);
    Val sum = products[0];
    for (uint32_t n = 1; n < terms; ++n) sum = sum + products[n];
    return plus_w ? sum + b[3] : sum;
}

Val smaller(Val a, Val b) { return select(ordered(a) < ordered(b), a, b); }
Val larger(Val a, Val b) { return select(ordered(a) >= ordered(b), a, b); }
Val is_below(Val a, Val b) { return select(ordered(a) < ordered(b), a.code->number(1, a.size), a.code->number(0, a.size)); }
Val is_not_below(Val a, Val b) { return select(ordered(a) >= ordered(b), a.code->number(1, a.size), a.code->number(0, a.size)); }

Val reciprocal(Val x) { return select(absolute(x) < kLeastNormal, with_sign_of(infinity(x), x), x.code->number(1) / x); }

Val reciprocal_clamped(Val x) {
    const Val size = least(greatest(absolute(reciprocal(x)), x.code->number(0x1p-64f)), x.code->number(0x1p64f));
    return select(is_nan(x), x, with_sign_of(size, x));
}

Val reciprocal_root(Val x) {
    const Val size = absolute(x);
    return select(size < kLeastNormal, infinity(x), inverse_root(size));
}

// The whole power is put together from its bits, so it is exact on every host. Beyond the range it is infinite above and 0 below, and infinite for what is not a number.
Four exponential(Val x) {
    Code& c = *x.code;
    const Val whole = round_down(x);
    const Int exponent = to_integer(greatest(least(whole, c.number(128)), c.number(-127)));
    return {float_of_bits(shift_left(exponent + c.integer(127), 23)), select(is_infinite(x), c.number(0), x - whole), power_of_two(x), c.number(1)};
}

Four logarithm_parts(Val x) {
    Code& c = *x.code;
    const Val size = absolute(x);
    const Int b = bits_of(size);
    const Cond none = size < kLeastNormal, beyond = b >= c.integer(kExponent);      // 0; infinite or not a number
    const Val lowest = c.bits(0xFF800000u);
    const Val exponent = to_float(shift_right(b, 23) + c.integer(-127));
    const Val mantissa = float_of_bits((b & c.integer(kMantissa)) | c.integer(kOne));
    return {select(none, lowest, select(beyond, size, exponent)), select(none, c.number(1), select(is_nan(x), x, mantissa)), select(none, lowest, select(beyond, size, logarithm(size))), c.number(1)};
}

// The power is clamped before it multiplies the logarithm, and the product obeys "0 times anything is 0": a power of 0 gives 1 for every base.
Four lit(Val v) {
    Code& c = *v.code;
    const Val diffuse = v[0], base = v[1], power = v[3];
    const Val limit = c.number(127.99609375f);
    const Val exponent = select(is_nan(power), power, least(greatest(power, -limit), limit));
    const Val log = select((absolute(base) < kLeastNormal) | (base < 0.0f), c.bits(0xFF800000u), logarithm(base));
    const Int sign = bits_of(diffuse);
    return {c.number(1), select(sign >= c.integer(1), diffuse, c.number(0)), select(sign >= c.integer(0x00800000), power_of_two(times(exponent, log)), c.number(0)), c.number(1)};
}

Int address(Val x) {
    const Val whole = round_down(x + 0.001f);
    return to_integer(select(absolute(whole) < 1024.0f, whole, x.code->number(1024)));
}

}  // namespace nue::legacy::xbox::gfx::vtx
