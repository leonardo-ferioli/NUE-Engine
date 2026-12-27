#!/usr/bin/env python3
"""Writes fpu_vectors.inc: operands and results of the SH-4's arithmetic, computed with exact fractions and rounded once.

    python fpu_vectors.py > fpu_vectors.inc

Nothing here uses the floating point of the machine it runs on. A result is the exact one, rounded as FPSCR.RM says (to the nearest, or towards zero), and with FPSCR.DN set what is too small for a normal number is zero,
as operand and as result. A result that is no number is the chip's NaN.

Left out, because hosts or the chip do something else there: an operand that is not a normal number while DN is clear (the chip refuses it), and with DN set a result that only rounding brings up to the smallest normal
number (whether that counts as small differs between x64 and ARM64).
"""
import random
from fractions import Fraction
from math import isqrt

SINGLE = (8, 23, 0x7FBFFFFF)
DOUBLE = (11, 52, 0x7FF7FFFFFFFFFFFF)
DN, PR = 1 << 18, 1 << 19
NAN = "nan"


def parts(bits, f):
    e, m, _ = f
    return bits >> (e + m) & 1, bits >> m & ((1 << e) - 1), bits & ((1 << m) - 1)


def small(bits, f):
    _, e, m = parts(bits, f)
    return e == 0 and m != 0


def value(bits, f, dn):
    """(sign, magnitude): a Fraction, "inf" or NAN."""
    s, e, m = parts(bits, f)
    bias = (1 << (f[0] - 1)) - 1
    if e == (1 << f[0]) - 1:
        return s, NAN if m else "inf"
    if e == 0:
        return s, Fraction(0) if dn or not m else Fraction(m) * Fraction(2) ** (1 - bias - f[1])
    return s, Fraction((1 << f[1]) + m) * Fraction(2) ** (e - bias - f[1])


def inf(s, f):
    return s << (f[0] + f[1]) | ((1 << f[0]) - 1) << f[1]


def round_to(s, x, f, zero, dn, sticky=False):
    """x: a magnitude, exact, or a little less than the exact one when `sticky`. None: one of the cases that are left out."""
    bias = (1 << (f[0] - 1)) - 1
    if x == 0 and not sticky:
        return s << (f[0] + f[1])
    e = 0
    while Fraction(2) ** (e + 64) <= x: e += 64
    while Fraction(2) ** e > x: e -= 64
    while Fraction(2) ** (e + 1) <= x: e += 1
    normal = e >= 1 - bias
    unit = max(e, 1 - bias) - f[1]
    scaled = x / Fraction(2) ** unit
    n = scaled.numerator // scaled.denominator
    rest = scaled - n
    half = Fraction(1, 2)
    if not zero and (rest > half or (rest == half and (sticky or n & 1))):
        n += 1
    if not normal and dn:
        if n >> f[1]: return None
        return s << (f[0] + f[1])
    if n >> (f[1] + 1):
        n >>= 1
        unit += 1
    exponent = unit + f[1] + bias if n >> f[1] else 0
    if exponent >= (1 << f[0]) - 1:
        return inf(s, f) - 1 if zero else inf(s, f)
    return s << (f[0] + f[1]) | exponent << f[1] | (n & ((1 << f[1]) - 1))


def add(a, b, f, zero, dn):
    """The sum of two values, rounded. a and b as value() has them."""
    if NAN in (a[1], b[1]): return f[2]
    if "inf" in (a[1], b[1]):
        if a[1] == b[1] and a[0] != b[0]: return f[2]
        return inf(a[0] if a[1] == "inf" else b[0], f)
    x = (-a[1] if a[0] else a[1]) + (-b[1] if b[0] else b[1])
    if x == 0: return round_to(a[0] & b[0], Fraction(0), f, zero, dn)
    return round_to(int(x < 0), abs(x), f, zero, dn)


def product(a, b):
    if NAN in (a[1], b[1]): return 0, NAN
    s = a[0] ^ b[0]
    if "inf" in (a[1], b[1]): return (0, NAN) if 0 in (a[1], b[1]) else (s, "inf")
    return s, a[1] * b[1]


def whole(x, f, zero, dn):
    return f[2] if x[1] == NAN else inf(x[0], f) if x[1] == "inf" else round_to(x[0], x[1], f, zero, dn)


def compute(op, fpscr, a, b, c):
    zero, dn, f = fpscr & 3 == 1, bool(fpscr & DN), DOUBLE if fpscr & PR else SINGLE
    x, y = value(a, f, dn), value(b, f, dn)
    if op == "fadd": return add(x, y, f, zero, dn)
    if op == "fsub": return add(x, (1 - y[0], y[1]), f, zero, dn)
    if op == "fmul": return whole(product(x, y), f, zero, dn)
    if op == "fdiv":
        if NAN in (x[1], y[1]) or (x[1] == y[1] == "inf") or (x[1] == 0 and y[1] == 0): return f[2]
        s = x[0] ^ y[0]
        if x[1] == "inf" or y[1] == 0: return inf(s, f)
        return round_to(s, Fraction(0) if y[1] == "inf" else x[1] / y[1], f, zero, dn)
    if op == "fmac":
        p = product(x, y)
        return add(p, value(c, f, dn), f, zero, dn)
    if op == "fsqrt":
        if x[1] == NAN or (x[0] and x[1] != 0): return f[2]
        if x[1] in (0, "inf"): return x[0] << (f[0] + f[1]) if x[1] == 0 else inf(0, f)
        scale = 1 << 1200                                        # an even power of two: the root to six hundred bits, and whether something is missing
        n = x[1].numerator * scale // x[1].denominator
        root = isqrt(n)
        return round_to(0, Fraction(root, 1 << 600), f, zero, dn, root * root != n or n * x[1].denominator != x[1].numerator * scale)
    if op == "fcmp_eq": return int(NAN not in (x[1], y[1]) and x[1] == y[1] and (x[0] == y[0] or x[1] == 0))
    if op == "fcmp_gt":
        if NAN in (x[1], y[1]): return 0
        real = [(-1 if v[0] else 1) * (Fraction(2) ** 2000 if v[1] == "inf" else v[1]) for v in (x, y)]
        return int(real[0] > real[1])
    if op == "ftrc":
        if x[1] == NAN: return 0x80000000
        if x[1] == "inf": return 0x80000000 if x[0] else 0x7FFFFFFF
        n = x[1].numerator // x[1].denominator
        n = -n if x[0] else n
        return max(-(1 << 31), min((1 << 31) - 1, n)) & 0xFFFFFFFF
    if op == "float_":
        n = a - (1 << 32) if a >> 31 else a
        return round_to(int(n < 0), Fraction(abs(n)), f, zero, dn)
    if op == "fcnvds": return whole(value(a, DOUBLE, dn), SINGLE, zero, dn)
    if op == "fcnvsd": return whole(value(a, SINGLE, dn), DOUBLE, zero, dn)
    raise ValueError(op)


chance = random.Random(4)


def pack(s, e, m, f):
    return s << (f[0] + f[1]) | e << f[1] | m


def edges(f, dn):
    bias, top, full = (1 << (f[0] - 1)) - 1, (1 << f[0]) - 2, (1 << f[1]) - 1
    out = [pack(0, 0, 0, f), pack(1, 0, 0, f), pack(0, bias, 0, f), pack(1, bias, 0, f), pack(0, bias + 1, 1 << (f[1] - 1), f), pack(0, bias, 1, f), pack(0, bias - 1, full, f), pack(0, top, full, f), pack(1, top, full, f),
           pack(0, 1, 0, f), pack(1, 1, 0, f), pack(0, 1, 1, f), pack(0, top + 1, 0, f), pack(1, top + 1, 0, f), f[2], pack(1, top + 1, 1 << (f[1] - 1), f)]
    return out + [pack(0, 0, 1, f), pack(1, 0, full, f)] if dn else out


def anything(f, spread=12):
    bias = (1 << (f[0] - 1)) - 1
    return pack(chance.getrandbits(1), bias + chance.randint(-spread, spread), chance.getrandbits(f[1]), f)


seen, lines = set(), []


def out(op, fpscr, a, b=0, c=0):
    if (op, fpscr, a, b, c) in seen: return
    seen.add((op, fpscr, a, b, c))
    r = compute(op, fpscr, a, b, c)
    if r is not None: lines.append("V(%s, %X, %X, %X, %X, %X)" % (op, fpscr, a, b, c, r))


MODES = [0, 1, DN, DN | 1]
for op in ("fadd", "fsub", "fmul", "fdiv", "fcmp_eq", "fcmp_gt"):
    for pr, f in ((0, SINGLE), (PR, DOUBLE)):
        for _ in range(26):                                      # ordinary numbers, in all four modes
            a = anything(f)
            b = anything(f, 3) if chance.random() < 0.8 else a
            if op == "fcmp_eq" and chance.random() < 0.5: b = a
            for mode in chance.sample(MODES, 2): out(op, pr | mode, a, b)
        e = edges(f, True)
        for _ in range(34): out(op, pr | chance.choice(MODES[2:]), chance.choice(e), chance.choice(e))
        e = edges(f, False)
        for _ in range(12): out(op, pr | chance.choice(MODES[:2]), chance.choice(e), chance.choice(e))
        if op != "fcmp_eq" and op != "fcmp_gt":                  # what ends below the normal numbers, and above all of them
            low, high = pack(0, 2, 12345, f), pack(1, (1 << f[0]) - 3, 54321, f)
            for mode in MODES:
                for a, b in ((low, low), (low, high), (high, low), (high, high), (low, pack(1, 2, 777, f))): out(op, pr | mode, a, b)
for pr, f in ((0, SINGLE), (PR, DOUBLE)):
    for mode in MODES:
        for a in edges(f, bool(mode & DN)): out("fsqrt", pr | mode, a)
        for _ in range(14): out("fsqrt", pr | mode, anything(f, 60) & ~(1 << (f[0] + f[1])))
    for mode in MODES[2:]:
        for a in edges(f, True) + [anything(f, 34) for _ in range(20)]: out("ftrc", pr | mode, a)
        e31 = (1 << (f[0] - 1)) - 1 + 31
        for a in (pack(0, e31, 0, f), pack(0, e31 - 1, (1 << f[1]) - 1, f), pack(1, e31, 0, f), pack(1, e31, 1, f), pack(1, e31, 1 << (f[1] - 1), f), pack(1, e31 - 1, (1 << f[1]) - 1, f)): out("ftrc", pr | mode, a)
        for a in (0, 1, 0xFFFFFFFF, 0x7FFFFFFF, 0x80000000, 0x01000001, 0x01000003, 0xFEFFFFFF, 0x12345678, 0x87654321): out("float_", pr | mode, a)
for mode in MODES:
    for a in edges(DOUBLE, bool(mode & DN)) + [anything(DOUBLE, 100) for _ in range(14)]: out("fcnvds", PR | mode, a)
    for shift in (-1, 0, 1):                                     # the largest single and what is just above it, and the middle between two singles
        out("fcnvds", PR | mode, 0x47EFFFFFF0000000 + shift)
        out("fcnvds", PR | mode, 0x3FF0000010000000 + shift)
        out("fcnvds", PR | mode, 0xBFF0000030000000 + shift)
    for a in edges(SINGLE, bool(mode & DN)) + [anything(SINGLE, 100) for _ in range(6)]: out("fcnvsd", PR | mode, a)
# One rounding. The product lies in the middle between two singles, and the sum is a hair away from it: a hair that a double cannot hold. Rounded twice, one of the two sides comes out wrong.
middle = pack(0, 127, 1 << 11, SINGLE)                           # (1 + 2^-12)^2 = 1 + 2^-11 + 2^-24
odd = pack(0, 127, 3 << 11, SINGLE)                              # (1 + 3 * 2^-12) * (1 + 2^-12): the neighbour below is odd
for mode in MODES:
    for x, y in ((middle, middle), (odd, middle)):
        for signs in range(4):
            for hair in (30, 50, 70, 100): out("fmac", mode, x ^ (signs & 1) << 31, y, pack(signs >> 1, hair, 0, SINGLE))
    for _ in range(40):
        a, b = anything(SINGLE), anything(SINGLE)
        p = compute("fmul", mode, a, b, 0)
        out("fmac", mode, a, b, p ^ 0x80000000 if chance.random() < 0.4 else anything(SINGLE, 24))                       # often what is left is only what the product's own rounding lost
    e = edges(SINGLE, bool(mode & DN))
    for _ in range(24): out("fmac", mode, chance.choice(e), chance.choice(e), chance.choice(e))

print("// Written by fpu_vectors.py. V(row of the table, FPSCR, operand, operand, operand, result), all in hexadecimal: bit patterns of singles, or of doubles when FPSCR has PR.")
for n in range(0, len(lines), 4): print(" ".join(lines[n:n + 4]))
