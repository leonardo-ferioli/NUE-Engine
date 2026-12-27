# Writes functions_table.hpp: what the x87 functions must answer, from integer arithmetic with 420 bits behind the point. Not part of the build: python make_table.py
# The reduction of fsin and its sisters is the processor's, with a pi of 66 bits; fpatan takes its pi from there too. Everything else is the mathematical function,
# rounded once to a double.
import math
import struct
from fractions import Fraction

P = 420
ONE = 1 << P
MASK = (1 << 64) - 1


def fixed(v):
    f = Fraction(v)
    return (f.numerator << P) // f.denominator


def mul(a, b):
    return (a * b) >> P


def series_ln2():
    t, s, k = ONE // 3, ONE // 3, 1
    while t:
        t //= 9
        k += 2
        s += t // k
    return 2 * s


LN2 = series_ln2()
HALF_PI = 0x3243F6A8885A308D3 << (P - 65)          # 66 bits


def sine_cosine(r):                                 # of |r| below 1
    s = c = k = 0
    t, a = ONE, abs(r)
    while t:
        if k & 1:
            s += -t if k & 2 else t
        else:
            c += -t if k & 2 else t
        k += 1
        t = mul(t, a) // k
    return (-s if r < 0 else s), c


def arc_tangent(t):                                 # 0 to 1: halved six times, then the series
    for _ in range(6):
        t = (t << P) // (ONE + math.isqrt((ONE << P) + t * t))
    s, p, k, sign, z = 0, t, 1, 1, mul(t, t)
    while p:
        s += sign * (p // k)
        p, k, sign = mul(p, z), k + 2, -sign
    return s << 6


def logarithm(m):                                   # of a fraction near 1: eight square roots, then 2 atanh((m - 1) / (m + 1))
    v = fixed(m)
    for _ in range(8):
        v = math.isqrt(v << P)
    u = (abs(v - ONE) << P) // (v + ONE)
    s, p, k, z = 0, u, 1, mul(u, u)
    while p:
        s += p // k
        p, k = mul(p, z), k + 2
    return (-2 if v < ONE else 2) * s << 8


def log2(v):                                        # of a positive fraction
    e = 0
    while v >= 2:
        n = max(1, (v.numerator.bit_length() - v.denominator.bit_length()) // 2)
        v, e = v / 2 ** n, e + n
    while v < 1:
        n = max(1, (v.denominator.bit_length() - v.numerator.bit_length()) // 2)
        v, e = v * 2 ** n, e - n
    if v > Fraction(3, 2):
        v, e = v / 2, e + 1
    return (logarithm(v) << P) // LN2 + e * ONE


def power(x):                                       # 2^x, |x| at most 1
    g = mul(fixed(abs(x)), LN2)
    s, t, k = 0, ONE, 0
    while t:
        s, k = s + t, k + 1
        t = mul(t, g) // k
    return (ONE << P) // s if x < 0 else s


def to_double(v, scale=0):                          # v / 2^P * 2^scale to the nearest double
    if not v:
        return 0.0
    a = abs(v)
    n = a.bit_length() - 53
    if n > 0:
        q, rest, half = a >> n, a & ((1 << n) - 1), 1 << (n - 1)
        q += rest > half or (rest == half and q & 1)
    else:
        q = a << -n
    r = math.ldexp(q, n - P + scale)
    return -r if v < 0 else r


def bits(v):
    return struct.unpack("<Q", struct.pack("<d", v))[0]


def reduced(x):
    v = fixed(abs(x))
    q, r = divmod(v, HALF_PI)
    if 2 * r > HALF_PI:
        q, r = q + 1, r - HALF_PI
    s, c = sine_cosine(r)
    values = (s, c, -s, -c)
    sign = -1 if x < 0 else 1
    return sign * values[q & 3], values[(q + 1) & 3]


def fsin(x):
    return to_double(reduced(x)[0])


def fcos(x):
    return to_double(reduced(x)[1])


def fptan(x):
    s, c = reduced(x)
    return to_double((s << P) // c)


def fpatan(y, x):                                   # st1, st0
    a, b = Fraction(abs(y)), Fraction(abs(x))
    if a > b:
        t = arc_tangent(fixed(b / a))
        v = HALF_PI + t if x < 0 else HALF_PI - t
    else:
        t = arc_tangent(fixed(a / b))
        v = 2 * HALF_PI - t if x < 0 else t
    return to_double(-v if y < 0 else v)


def product(y, v):                                  # y times a fixed number
    m, e = math.frexp(y)
    return to_double(int(m * 2 ** 53) * v, e - 53)


def fyl2x(y, x):
    return product(y, log2(Fraction(x)))


def fyl2xp1(y, x):
    return product(y, log2(1 + Fraction(x)))


def f2xm1(x):
    return to_double(power(x) - ONE)


# ---- arguments: the same generator as in functions.cpp

class Random:
    def __init__(self, seed):
        self.state = seed

    def next(self):                                 # splitmix64
        self.state = (self.state + 0x9E3779B97F4A7C15) & MASK
        z = self.state
        z = ((z ^ (z >> 30)) * 0xBF58476D1CE4E5B9) & MASK
        z = ((z ^ (z >> 27)) * 0x94D049BB133111EB) & MASK
        return z ^ (z >> 31)

    def real(self, low, high, sign=True):           # any significand, an exponent of [low, high]
        a, b = self.next(), self.next()
        return struct.unpack("<d", struct.pack("<Q", ((b >> 63 if sign else 0) << 63) | (1023 + low + b % (high - low + 1)) << 52 | a >> 12))[0]


COUNT = 3000
ONE_ARGUMENT = {
    "fsin": (fsin, (-30, 40), [1e-9, 0.5, math.pi / 4, 1.0, 1.5707963267948966, 3.141592653589793, -3.141592653589793, 6.283185307179586, 100.0, -355.0, 1e6, 710.0, 1e18, 9.2e18]),
    "fcos": (fcos, (-30, 40), [1e-9, 0.5, math.pi / 4, 1.0, 1.5707963267948966, 4.71238898038469, 3.141592653589793, -2.0, 100.0, 1e6, 1e18, 9.2e18]),
    "fptan": (fptan, (-30, 40), [1e-9, 0.5, math.pi / 4, -math.pi / 4, 1.0, 1.5707963267948966, 3.141592653589793, 2.0, 100.0, 1e6, 1e18]),
    "f2xm1": (f2xm1, (-40, -1), [-1e-20, 0.015625, -0.015625, 0.015624999999999, 0.5, -0.5, 0.25, 0.999999999999, -0.999999999999, 0.3010299956639812, -0.1]),
}
TWO_ARGUMENTS = {                                   # st1, st0
    "fpatan": (fpatan, (-20, 20, True), (-20, 20, True), [(1.0, 1.0), (1.0, -1.0), (-1.0, -1.0), (1.0, 2.0), (3.0, 2.0), (-3.0, 4.0), (1e300, 1.0), (1e-300, -1.0), (0.1, 3.2), (5.0, 1e-5)]),
    "fyl2x": (fyl2x, (-20, 20, True), (-40, 40, False), [(1.0, 10.0), (1.0, 2.0), (1.0, 8.0), (3.0, 0.5), (1.0, 3.0), (0.30102999566398120, 1000.0), (0.6931471805599453, 1e300), (1.0, 1.0000000000000002), (1.0, 0.9999999999999999), (2.0, 1.4142135623730951), (-1.0, 5e-324), (1.0, 1e-310)]),
    "fyl2xp1": (fyl2xp1, (-20, 20, True), (-60, -2, True), [(1.0, -1e-17), (0.6931471805599453, 0.01), (1.0, -0.25), (1.0, 0.4142135623730950), (1.0, -0.2928932188134524), (3.0, 0.0078125), (3.0, -0.0078125), (1.0, 1.0), (1.0, 3.0)]),
}


def digest(values):
    h = 0xCBF29CE484222325
    for v in values:
        h = ((h ^ bits(v)) * 0x100000001B3) & MASK
    return h


def main():
    out = ["// Written by make_table.py: arguments and what the function answers, as the bits of doubles.", "#pragma once", "#include <cstdint>", "",
           "struct Row { uint64_t st1, st0, result; };", "// `digest` is over the answers to `count` arguments of Random(seed); see functions.cpp.",
           "struct Expected { const char* name; const Row* rows; int row_count; uint64_t seed; int low1, high1; bool signed1; int low0, high0; bool signed0; int count; uint64_t digest; };", ""]
    ends = []
    for seed, (name, (f, (low, high), rows)) in enumerate(ONE_ARGUMENT.items(), 1):
        out += [f"static const Row k_{name}[] = {{"] + [f"    {{0, 0x{bits(x):016X}, 0x{bits(f(x)):016X}}}," for x in rows] + ["};"]
        r = Random(seed)
        ends.append(f'    {{"{name}", k_{name}, {len(rows)}, {seed}, 0, 0, false, {low}, {high}, true, {COUNT}, 0x{digest(f(r.real(low, high)) for _ in range(COUNT)):016X}}},')
    for seed, (name, (f, one, zero, rows)) in enumerate(TWO_ARGUMENTS.items(), 101):
        out += [f"static const Row k_{name}[] = {{"] + [f"    {{0x{bits(y):016X}, 0x{bits(x):016X}, 0x{bits(f(y, x)):016X}}}," for y, x in rows] + ["};"]
        r = Random(seed)
        values = []
        for _ in range(COUNT):
            y = r.real(*one)
            values.append(f(y, r.real(*zero)))
        flag = lambda b: "true" if b else "false"
        ends.append(f'    {{"{name}", k_{name}, {len(rows)}, {seed}, {one[0]}, {one[1]}, {flag(one[2])}, {zero[0]}, {zero[1]}, {flag(zero[2])}, {COUNT}, 0x{digest(values):016X}}},')
    out += ["static const Expected kExpected[] = {"] + ends + ["};", ""]
    with open("functions_table.hpp", "w", encoding="utf-8", newline="\n") as file:
        file.write("\n".join(out))


if __name__ == "__main__":
    main()
