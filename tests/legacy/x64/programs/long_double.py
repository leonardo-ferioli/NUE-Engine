# Writes long_double_expected.inc: what long_double.c reports, calculated with exact fractions and rounded after every operation to the 64 bits of an x87
# register. It is run by hand when long_double.c changes; the tests compare the file with the C compiler's own x87 code on every machine that has it.
#   python long_double.py > long_double_expected.inc
from fractions import Fraction
from math import isqrt
import struct

SEED = 0x0123456789ABCDEF                                  # kSeed of run_program.cpp


def rounded(v, bits=64):
    """v to `bits` bits, half to even; no result here is near the ends of the exponent."""
    v = Fraction(v)
    if v == 0:
        return v
    sign, a = (-1, -v) if v < 0 else (1, v)
    e = a.numerator.bit_length() - a.denominator.bit_length()
    if Fraction(2) ** e > a:
        e -= 1
    unit = Fraction(2) ** (e - bits + 1)
    return sign * round(a / unit) * unit                   # Python rounds a half to even


def root(v):
    """The square root: enough bits exactly, and one more that says that there was something behind them."""
    shift = 200
    scaled = v * Fraction(2) ** (2 * shift)
    whole = scaled.numerator // scaled.denominator
    r = isqrt(whole)
    exact = r * r == whole and scaled.denominator == 1
    return rounded(Fraction(2 * r + (0 if exact else 1), 2) / Fraction(2) ** shift)


def long_words(v):
    v = Fraction(v)
    if v == 0:
        return 0, 0
    a = abs(v)
    e = a.numerator.bit_length() - a.denominator.bit_length()
    if Fraction(2) ** e > a:
        e -= 1
    mantissa = a / Fraction(2) ** (e - 63)
    assert mantissa.denominator == 1
    return int(mantissa), (e + 16383) | (0x8000 if v < 0 else 0)


lines = []


def put(name, value):
    lines.append((name, value & 0xFFFFFFFFFFFFFFFF))


def put_long(name, v):
    mantissa, top = long_words(v)
    put(name, mantissa)
    put("  and its sign and exponent", top)


def whole(v):
    return int(v)                                          # towards zero


def add(a, b): return rounded(a + b)
def subtract(a, b): return rounded(a - b)
def multiply(a, b): return rounded(a * b)
def divide(a, b): return rounded(a / b)


n = rounded(SEED)
put_long("number", n)
put_long("third", divide(n, 3))
put_long("root", root(n))
harmonic, e, term = Fraction(0), Fraction(1), Fraction(1)
for i in range(1, 101):
    harmonic = add(harmonic, divide(Fraction(1), i))
for i in range(1, 26):
    term = divide(term, i)
    e = add(e, term)
put_long("harmonic", harmonic)
put_long("e", e)
operations = [add, subtract, multiply, divide]
v, w, step = n, divide(Fraction(1), 7), rounded(Fraction(3, 10))
for i in range(40):
    v = operations[(i * 7 + 3) & 3](v, w)
    w = operations[i & 1](w, step)
put_long("operations", v)
tenth, tenth_float, seven = Fraction(0.1), rounded(Fraction(0.1), 24), rounded(Fraction(0.7), 24)
assert float(tenth_float) == struct.unpack("<f", struct.pack("<f", 0.1))[0]
put_long("mixed", subtract(add(multiply(Fraction(-3), e), multiply(tenth, harmonic)), seven))
put_long("negative", -harmonic)
seventh = divide(n, 7)
put("as double", struct.unpack("<Q", struct.pack("<d", float(rounded(seventh, 53))))[0])
put("as float", struct.unpack("<I", struct.pack("<f", float(rounded(seventh, 24))))[0])
put("as s64", whole(divide(-n, 7)))
put("as s32", whole(multiply(harmonic, Fraction(-1000))))
put("as u64", whole(multiply(harmonic, Fraction(3 * 10 ** 18))))
put_long("from u64", rounded((SEED * 0x9E3779B97F4A7C15) & 0xFFFFFFFFFFFFFFFF | 1 << 63))
put_long("from double", add(tenth, tenth_float))


def order(a, b): return (a < b) | (a == b) << 1 | (a > b) << 2 | (a <= b) << 3


put("order", order(e, harmonic) | order(harmonic, e) << 8 | order(e, e) << 16 | 1 << 28)

print("// Written by long_double.py: what long_double.c reports, from exact fractions.")
for name, value in lines:
    print('{"%s", 0x%Xull},' % (name, value))
